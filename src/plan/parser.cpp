#include "pulse/plan/parser.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <utility>

namespace pulse::plan {
namespace {

enum class TokenKind { Command, Sequential, Parallel, Targets };

struct Token {
    TokenKind kind;
    std::string text;
    SourceLocation location;
};

bool is_space(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r';
}

std::string trim(std::string_view value) {
    std::size_t first = 0;
    while (first < value.size() && is_space(value[first])) ++first;
    std::size_t last = value.size();
    while (last > first && is_space(value[last - 1])) --last;
    return std::string(value.substr(first, last - first));
}

void add_error(std::vector<ParseError>& errors, SourceLocation location,
               std::string message) {
    errors.push_back({location, std::move(message)});
}

// Operators are recognized only outside quoted strings and when not escaped.
// The command text itself is preserved for the shell; this is not a shell parser.
std::vector<Token> lex_line(std::string_view line, std::size_t line_number,
                            std::vector<ParseError>& errors) {
    std::vector<Token> tokens;
    std::string current;
    char quote = '\0';
    bool escaped = false;
    std::size_t command_column = 1;
    bool command_has_content = false;

    auto flush_command = [&](std::size_t next_column) {
        const std::string value = trim(current);
        if (!value.empty()) {
            tokens.push_back({TokenKind::Command, value,
                              {line_number, command_column}});
        }
        current.clear();
        command_has_content = false;
        command_column = next_column;
    };

    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];

        if (escaped) {
            current.push_back(c);
            escaped = false;
            command_has_content = true;
            continue;
        }

        if (quote == '\'') {
            current.push_back(c);
            if (c == '\'') quote = '\0';
            command_has_content = true;
            continue;
        }

        if (c == '\\' && quote != '\'') {
            current.push_back(c);
            escaped = true;
            command_has_content = true;
            continue;
        }

        if (quote != '\0') {
            current.push_back(c);
            if (c == quote) quote = '\0';
            command_has_content = true;
            continue;
        }

        if (c == '\'' || c == '"') {
            if (!command_has_content) command_column = i + 1;
            quote = c;
            current.push_back(c);
            command_has_content = true;
            continue;
        }

        if (i + 2 < line.size() && c == '<' &&
            line[i + 1] == '<' && line[i + 2] == '<') {
            flush_command(i + 1);
            const std::string_view raw_targets = line.substr(i + 3);
            std::size_t leading = 0;
            while (leading < raw_targets.size() && is_space(raw_targets[leading])) ++leading;
            tokens.push_back({TokenKind::Targets, trim(raw_targets),
                              {line_number, i + 4 + leading}});
            return tokens;
        }

        if (i + 1 < line.size() && c == '+' && line[i + 1] == '+') {
            flush_command(i + 1);
            tokens.push_back({TokenKind::Sequential, {}, {line_number, i + 1}});
            ++i;
            command_column = i + 2;
            continue;
        }

        if (i + 1 < line.size() && c == '/' && line[i + 1] == '/') {
            flush_command(i + 1);
            tokens.push_back({TokenKind::Parallel, {}, {line_number, i + 1}});
            ++i;
            command_column = i + 2;
            continue;
        }

        if (!command_has_content && !is_space(c)) command_column = i + 1;
        current.push_back(c);
        if (!is_space(c)) command_has_content = true;
    }

    if (escaped) {
        add_error(errors, {line_number, line.size()},
                  "line ends with an escape character");
    }
    if (quote != '\0') {
        add_error(errors, {line_number, line.size()},
                  "unterminated quoted string");
    }

    flush_command(line.size() + 1);
    return tokens;
}

bool valid_target(std::string_view target) {
    if (target.empty() || target.front() == '-') return false;

    // Pulse groups use exactly one leading '@'. They are not SSH destinations.
    if (target.front() == '@') {
        target.remove_prefix(1);
        if (target.empty()) return false;
        for (char c : target) {
            const auto u = static_cast<unsigned char>(c);
            if (!(std::isalnum(u) || c == '_' || c == '-' || c == '.')) return false;
        }
        return true;
    }

    // SSH destination: alias/hostname, user@hostname, or user@[IPv6].
    const auto first_at = target.find('@');
    if (first_at != std::string_view::npos &&
        target.find('@', first_at + 1) != std::string_view::npos) return false;

    const std::string_view host = first_at == std::string_view::npos
                                      ? target : target.substr(first_at + 1);
    if (host.empty()) return false;

    if (first_at != std::string_view::npos) {
        const auto user = target.substr(0, first_at);
        if (user.empty()) return false;
        for (char c : user) {
            const auto u = static_cast<unsigned char>(c);
            if (!(std::isalnum(u) || c == '_' || c == '-')) return false;
        }
    }

    // Brackets are reserved for a complete IPv6 literal; reject unbalanced,
    // nested, or partially bracketed host names before SSH sees them.
    if (host.front() == '[') {
        if (host.size() < 3 || host.back() != ']') return false;
        for (std::size_t i = 1; i + 1 < host.size(); ++i) {
            const char c = host[i];
            const auto u = static_cast<unsigned char>(c);
            if (!(std::isxdigit(u) || c == ':' || c == '.')) return false;
        }
        return host.find(':') != std::string_view::npos &&
               host.find('[', 1) == std::string_view::npos &&
               host.find(']') == host.size() - 1;
    }

    if (host.find('[') != std::string_view::npos ||
        host.find(']') != std::string_view::npos) return false;

    for (char c : host) {
        const auto u = static_cast<unsigned char>(c);
        if (!(std::isalnum(u) || c == '_' || c == '-' || c == '.')) return false;
    }
    return true;
}

void parse_targets(const Token& token, Wave& wave,
                   std::vector<ParseError>& errors) {
    wave.has_explicit_targets = true;
    if (token.text.empty()) {
        add_error(errors, token.location,
                  "target list after '<<<' must not be empty");
        return;
    }

    std::size_t begin = 0;
    while (begin <= token.text.size()) {
        const std::size_t comma = token.text.find(',', begin);
        const std::size_t end = comma == std::string::npos
                                    ? token.text.size() : comma;
        const std::string_view raw_target =
            std::string_view(token.text).substr(begin, end - begin);
        std::size_t leading = 0;
        while (leading < raw_target.size() && is_space(raw_target[leading])) ++leading;
        const std::string target = trim(raw_target);

        const SourceLocation target_location{
            token.location.line, token.location.column + begin + leading};
        if (!valid_target(target)) {
            add_error(errors, target_location,
                      "invalid or empty machine target in target list");
        } else if (std::find(wave.targets.begin(), wave.targets.end(), target) !=
                   wave.targets.end()) {
            add_error(errors, target_location,
                      "duplicate machine target '" + target + "'");
        } else {
            wave.targets.push_back(target);
        }

        if (comma == std::string::npos) break;
        begin = comma + 1;
    }
}

void parse_line(std::string_view line, std::size_t line_number,
                ExecutionPlan& plan, std::vector<ParseError>& errors) {
    const std::size_t errors_before = errors.size();
    const auto tokens = lex_line(line, line_number, errors);

    Wave wave;
    wave.location = {line_number, 1};
    wave.sequences.emplace_back();

    bool expecting_command = true;
    bool targets_seen = false;

    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const Token& token = tokens[i];

        if (token.kind == TokenKind::Targets) {
            if (targets_seen) {
                add_error(errors, token.location,
                          "only one '<<<' clause is allowed per wave");
                continue;
            }
            targets_seen = true;
            if (expecting_command) {
                add_error(errors, token.location,
                          "'<<<' must follow a non-empty command");
            }
            parse_targets(token, wave, errors);
            if (i + 1 != tokens.size()) {
                add_error(errors, token.location,
                          "nothing may follow the target list");
            }
            break;
        }

        if (token.kind == TokenKind::Command) {
            if (!expecting_command) {
                add_error(errors, token.location,
                          "missing operator between commands");
            }
            wave.sequences.back().commands.push_back(
                {token.text, token.location});
            expecting_command = false;
            continue;
        }

        if (expecting_command) {
            add_error(errors, token.location,
                      "operator is missing a command before it");
            continue;
        }

        if (token.kind == TokenKind::Sequential) {
            expecting_command = true;
        } else if (token.kind == TokenKind::Parallel) {
            wave.sequences.emplace_back();
            expecting_command = true;
        }
    }

    if (expecting_command) {
        add_error(errors, {line_number, line.size() + 1},
                  "plan line ends with an operator or contains no command");
    }

    for (const auto& sequence : wave.sequences) {
        if (sequence.commands.empty()) {
            add_error(errors, wave.location,
                      "parallel sequence must contain at least one command");
        }
    }

    if (errors.size() == errors_before) {
        plan.waves.push_back(std::move(wave));
    }
}

} // namespace

ParseResult parse(std::string_view input) {
    ParseResult result;
    std::size_t line_number = 1;
    std::size_t offset = 0;

    while (offset < input.size()) {
        const std::size_t newline = input.find('\n', offset);
        const std::size_t end = newline == std::string_view::npos
                                    ? input.size() : newline;
        const std::string_view line = input.substr(offset, end - offset);
        const std::string stripped = trim(line);

        // Only full-line comments are comments. '#' inside a command is passed
        // through unchanged because it may be meaningful to the user's shell.
        if (!stripped.empty() && stripped.front() != '#') {
            if (stripped != "~") {
                parse_line(line, line_number, result.plan, result.errors);
            }
            // A standalone '~' is an explicit wave boundary. Physical lines
            // already delimit waves, so it intentionally creates no AST node.
        }

        if (newline == std::string_view::npos) break;
        offset = newline + 1;
        ++line_number;
    }

    // All-or-nothing contract: callers never receive a partially executable plan.
    if (!result.errors.empty()) result.plan.waves.clear();
    return result;
}

} // namespace pulse::plan
