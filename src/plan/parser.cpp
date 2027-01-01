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

        bool is_space(const char c) noexcept {
            return c == ' ' || c == '\t' || c == '\r';
        }

        std::string trim(const std::string_view value) {
            std::size_t first = 0;
            while (first < value.size() && is_space(value[first])) ++first;
            std::size_t last = value.size();
            while (last > first && is_space(value[last - 1])) --last;
            return std::string(value.substr(first, last - first));
        }

        void add_error(std::vector<ParseError> &errors, const SourceLocation location,
                       std::string message) {
            errors.push_back({.location = location, .message = std::move(message)});
        }

        bool is_assignment(const std::string_view word) {
            const auto equals = word.find('=');
            if (equals == 0 || equals == std::string_view::npos) return false;
            const auto first = static_cast<unsigned char>(word.front());
            if (!std::isalpha(first) && word.front() != '_') return false;
            for (std::size_t i = 1; i < equals; ++i) {
                const auto c = static_cast<unsigned char>(word[i]);
                if (!std::isalnum(c) && word[i] != '_') return false;
            }
            return true;
        }

        // Recognize literal command names, not arbitrary shell arguments. Shell
        // expansions and scripts cannot be resolved by static validation.
        std::size_t find_pulse_command(const std::string_view text, std::size_t &position,
                                       bool &nesting_exceeded, const char end = '\0',
                                       const std::size_t depth = 0) {
            if (depth > 128) {
                nesting_exceeded = true;
                return position;
            }
            bool command_expected = true;
            bool wrapper_options = false;
            bool option_argument = false;
            std::string wrapper;
            std::string word;
            std::size_t word_start = position;

            const auto check_word = [&]() -> std::size_t {
                if (word.empty()) return std::string_view::npos;
                const std::string_view name = std::string_view(word).substr(word.find_last_of('/') + 1);
                const std::size_t found = command_expected && !option_argument && name == "pulse"
                                              ? word_start : std::string_view::npos;
                if (command_expected) {
                    if (option_argument) {
                        option_argument = false;
                    } else if (name == "env" || name == "sudo" || name == "command" ||
                               name == "exec" || name == "time") {
                        wrapper_options = true;
                        wrapper = name;
                    } else if (wrapper_options && word == "--") {
                        wrapper_options = false;
                    } else if (wrapper_options && word.front() == '-') {
                        option_argument = (wrapper == "env" &&
                                           (word == "-u" || word == "--unset" ||
                                            word == "-C" || word == "--chdir")) ||
                                          (wrapper == "sudo" &&
                                           (word == "-u" || word == "--user" ||
                                            word == "-g" || word == "--group" ||
                                            word == "-h" || word == "--host" ||
                                            word == "-p" || word == "--prompt" ||
                                            word == "-C" || word == "--close-from" ||
                                            word == "-D" || word == "--chdir" ||
                                            word == "-R" || word == "--chroot" ||
                                            word == "-T" || word == "--command-timeout"));
                    } else if (is_assignment(word) || word == "if" || word == "then" ||
                               word == "elif" || word == "else" || word == "do" ||
                               word == "while" || word == "until" || word == "!") {
                        // Shell prefixes precede another command.
                    } else {
                        command_expected = false;
                        wrapper_options = false;
                    }
                }
                word.clear();
                return found;
            };

            char quote = '\0';
            while (position < text.size()) {
                const char c = text[position];
                if (quote == '\0' && end != '\0' && c == end) {
                    const auto found = check_word();
                    ++position;
                    return found;
                }
                if (c == '\\' && quote != '\'' && position + 1 < text.size()) {
                    if (word.empty()) word_start = position;
                    word.push_back(text[position + 1]);
                    position += 2;
                    continue;
                }
                if (quote != '\'' && c == '$' && position + 1 < text.size() &&
                    text[position + 1] == '(') {
                    position += 2;
                    const auto found = find_pulse_command(text, position, nesting_exceeded, ')', depth + 1);
                    if (found != std::string_view::npos) return found;
                    continue;
                }
                if (quote != '\'' && c == '`') {
                    ++position;
                    const auto found = find_pulse_command(text, position, nesting_exceeded, '`', depth + 1);
                    if (found != std::string_view::npos) return found;
                    continue;
                }
                if ((c == '\'' || c == '"') && (quote == '\0' || quote == c)) {
                    if (word.empty()) word_start = position;
                    quote = quote == '\0' ? c : '\0';
                    ++position;
                    continue;
                }
                if (quote == '\0' && (is_space(c) || c == ';' || c == '|' || c == '&' ||
                                       c == '(' || c == ')' || c == '<' || c == '>')) {
                    const auto found = check_word();
                    if (found != std::string_view::npos) return found;
                    if (!is_space(c) && c != '<' && c != '>') {
                        command_expected = true;
                        wrapper_options = false;
                        option_argument = false;
                    }
                    ++position;
                    continue;
                }
                if (word.empty()) word_start = position;
                word.push_back(c);
                ++position;
            }
            return check_word();
        }

        // Operators are recognized only outside quoted strings and when not escaped.
        // The command text itself is preserved for the shell; this is not a shell parser.
        std::vector<Token> lex_line(const std::string_view line, const std::size_t line_number,
                                    std::vector<ParseError> &errors) {
            std::vector<Token> tokens;
            std::string current;
            char quote = '\0';
            bool escaped = false;
            std::size_t command_column = 1;
            bool command_has_content = false;

            auto flush_command = [&](const std::size_t next_column) {
                if (const std::string value = trim(current); !value.empty()) {
                    tokens.push_back({
                        .kind = TokenKind::Command, .text = value,
                        .location = {.line = line_number, .column = command_column}
                    });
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
                    tokens.push_back({
                        .kind = TokenKind::Targets, .text = trim(raw_targets),
                        .location = {.line = line_number, .column = i + 4 + leading}
                    });
                    return tokens;
                }

                if (i + 1 < line.size() && c == '+' && line[i + 1] == '+') {
                    flush_command(i + 1);
                    tokens.push_back({
                        .kind = TokenKind::Sequential, .text = {}, .location = {.line = line_number, .column = i + 1}
                    });
                    ++i;
                    command_column = i + 2;
                    continue;
                }

                if (i + 1 < line.size() && c == '/' && line[i + 1] == '/') {
                    flush_command(i + 1);
                    tokens.push_back({
                        .kind = TokenKind::Parallel, .text = {}, .location = {.line = line_number, .column = i + 1}
                    });
                    ++i;
                    command_column = i + 2;
                    continue;
                }

                if (!command_has_content && !is_space(c)) command_column = i + 1;
                current.push_back(c);
                if (!is_space(c)) command_has_content = true;
            }

            if (escaped) {
                add_error(errors, {.line = line_number, .column = line.size()},
                          "line ends with an escape character");
            }
            if (quote != '\0') {
                add_error(errors, {.line = line_number, .column = line.size()},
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
                for (const char c: target) {
                    if (const auto u = static_cast<unsigned char>(c); !(
                        std::isalnum(u) || c == '_' || c == '-' || c == '.'))
                        return false;
                }
                return true;
            }

            // SSH destination: alias/hostname, user@hostname, or user@[IPv6].
            const auto first_at = target.find('@');
            if (first_at != std::string_view::npos &&
                target.find('@', first_at + 1) != std::string_view::npos)
                return false;

            const std::string_view host = first_at == std::string_view::npos
                                              ? target
                                              : target.substr(first_at + 1);
            if (host.empty()) return false;

            if (first_at != std::string_view::npos) {
                const auto user = target.substr(0, first_at);
                if (user.empty()) return false;
                for (char c: user) {
                    if (const auto u = static_cast<unsigned char>(c); !(std::isalnum(u) || c == '_' || c == '-'))
                        return
                                false;
                }
            }

            // Brackets are reserved for a complete IPv6 literal; reject unbalanced,
            // nested, or partially bracketed host names before SSH sees them.
            if (host.front() == '[') {
                if (host.size() < 3 || host.back() != ']') return false;
                for (std::size_t i = 1; i + 1 < host.size(); ++i) {
                    const char c = host[i];
                    if (const auto u = static_cast<unsigned char>(c); !(std::isxdigit(u) || c == ':' || c == '.'))
                        return false;
                }
                return host.find(':') != std::string_view::npos &&
                       host.find('[', 1) == std::string_view::npos &&
                       host.find(']') == host.size() - 1;
            }

            if (host.find('[') != std::string_view::npos ||
                host.find(']') != std::string_view::npos)
                return false;

            for (const char c: host) {
                if (const auto u = static_cast<unsigned char>(c); !(
                    std::isalnum(u) || c == '_' || c == '-' || c == '.'))
                    return false;
            }
            return true;
        }

        void parse_targets(const Token &token, Wave &wave,
                           std::vector<ParseError> &errors) {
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
                                            ? token.text.size()
                                            : comma;
                const std::string_view raw_target =
                        std::string_view(token.text).substr(begin, end - begin);
                std::size_t leading = 0;
                while (leading < raw_target.size() && is_space(raw_target[leading])) ++leading;
                const std::string target = trim(raw_target);

                const SourceLocation target_location{
                    token.location.line, token.location.column + begin + leading
                };
                if (!valid_target(target)) {
                    add_error(errors, target_location,
                              "invalid or empty machine target in target list");
                } else if (std::ranges::find(wave.targets, target) !=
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

        void parse_line(const std::string_view line, const std::size_t line_number,
                        ExecutionPlan &plan, std::vector<ParseError> &errors) {
            const std::size_t errors_before = errors.size();
            const auto tokens = lex_line(line, line_number, errors);

            Wave wave;
            wave.location = {.line = line_number, .column = 1};
            wave.sequences.emplace_back();

            bool expecting_command = true;
            bool targets_seen = false;

            for (std::size_t i = 0; i < tokens.size(); ++i) {
                const Token &token = tokens[i];
                if (token.kind == TokenKind::Targets) {
                    if (targets_seen) {
                        add_error(errors, {.line = token.location.line, .column = token.location.column},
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
                    std::size_t position = 0;
                    bool nesting_exceeded = false;
                    if (const auto recursive_call = find_pulse_command(token.text, position, nesting_exceeded);
                        recursive_call != std::string_view::npos) {
                        add_error(errors, {.line = token.location.line,
                                           .column = token.location.column + recursive_call},
                                  nesting_exceeded ? "command substitution nesting limit exceeded"
                                                   : "a plan cannot invoke pulse recursively");
                    }
                    if (!expecting_command) {
                        add_error(errors, token.location,
                                  "missing operator between commands");
                    }
                    wave.sequences.back().commands.push_back(
                        {.text = token.text, .location = token.location});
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
                add_error(errors, {.line = line_number, .column = line.size() + 1},
                          "plan line ends with an operator or contains no command");
            }

            for (const auto &[commands]: wave.sequences) {
                if (commands.empty()) {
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
                                        ? input.size()
                                        : newline;
            const std::string_view line = input.substr(offset, end - offset);

            // Only full-line comments are comments. '#' inside a command is passed
            // through unchanged because it may be meaningful to the user's shell.
            if (const std::string stripped = trim(line); !stripped.empty() && stripped.front() != '#') {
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
