#include "pulse/plan/parser.hpp"
#include <cctype>
#include <string>
#include <string_view>
#include <utility>

namespace pulse::plan {
namespace {
enum class Kind { Command, Sequential, Parallel, Targets };
struct Token { Kind kind; std::string value; SourceLocation location; };

bool space(char c) { return c == ' ' || c == '\t' || c == '\r'; }
std::string trim(std::string_view s) {
    std::size_t a = 0, b = s.size();
    while (a < b && space(s[a])) ++a;
    while (b > a && space(s[b - 1])) --b;
    return std::string(s.substr(a, b - a));
}
void error(std::vector<ParseError>& out, SourceLocation loc, std::string msg) {
    out.push_back({loc, std::move(msg)});
}

std::vector<Token> scan(std::string_view line, std::size_t line_no,
                        std::vector<ParseError>& errors) {
    std::vector<Token> out;
    std::string command;
    char quote = '\0';
    bool escaped = false;
    std::size_t command_col = 1;
    bool has_nonspace = false;

    auto flush = [&](std::size_t col) {
        auto value = trim(command);
        if (!value.empty()) out.push_back({Kind::Command, std::move(value), {line_no, command_col}});
        command.clear();
        has_nonspace = false;
        command_col = col;
    };

    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (escaped) { command.push_back(c); escaped = false; has_nonspace = true; continue; }
        if (quote == '\'') {
            command.push_back(c);
            if (c == '\'') quote = '\0';
            has_nonspace = true;
            continue;
        }
        if (c == '\\' && quote != '\'') {
            command.push_back(c); escaped = true; has_nonspace = true; continue;
        }
        if (quote != '\0') {
            command.push_back(c);
            if (c == quote) quote = '\0';
            has_nonspace = true;
            continue;
        }
        if (c == '\'' || c == '"') {
            if (!has_nonspace) command_col = i + 1;
            quote = c; command.push_back(c); has_nonspace = true; continue;
        }

        if (i + 2 < line.size() && c == '<' && line[i+1] == '<' && line[i+2] == '<') {
            flush(i + 1);
            out.push_back({Kind::Targets, trim(line.substr(i + 3)), {line_no, i + 1}});
            return out;
        }
        if (i + 1 < line.size() && c == '+' && line[i+1] == '+') {
            flush(i + 1);
            out.push_back({Kind::Sequential, {}, {line_no, i + 1}});
            ++i; command_col = i + 2; continue;
        }
        if (i + 1 < line.size() && c == '/' && line[i+1] == '/') {
            flush(i + 1);
            out.push_back({Kind::Parallel, {}, {line_no, i + 1}});
            ++i; command_col = i + 2; continue;
        }
        if (!has_nonspace && !space(c)) command_col = i + 1;
        command.push_back(c);
        if (!space(c)) has_nonspace = true;
    }
    if (escaped) error(errors, {line_no, line.size()}, "line ends with an escape character");
    if (quote != '\0') error(errors, {line_no, line.size()}, "unterminated quoted string");
    flush(line.size() + 1);
    return out;
}

bool valid_target(std::string_view target) {
    if (target.empty()) return false;
    if (target.front() == '@') target.remove_prefix(1);
    if (target.empty()) return false;
    for (char c : target) {
        const auto u = static_cast<unsigned char>(c);
        if (!(std::isalnum(u) || c == '_' || c == '-' || c == '.' || c == '@' || c == ':'))
            return false;
    }
    return true;
}

bool has_unquoted_tilde(std::string_view line) {
    char quote = '\0'; bool escaped = false;
    for (char c : line) {
        if (escaped) { escaped = false; continue; }
        if (c == '\\' && quote != '\'') { escaped = true; continue; }
        if (quote == '\'') { if (c == '\'') quote = '\0'; continue; }
        if (quote != '\0') { if (c == quote) quote = '\0'; continue; }
        if (c == '\'' || c == '"') quote = c;
        else if (c == '~') return true;
    }
    return false;
}

void parse_line(std::string_view line, std::size_t line_no,
                ExecutionPlan& plan, std::vector<ParseError>& errors) {
    auto tokens = scan(line, line_no, errors);
    if (tokens.empty()) {
        error(errors, {line_no, 1}, "expected a command");
        return;
    }
    Wave wave; wave.location = {line_no, 1}; wave.sequences.emplace_back();
    bool need_command = true;
    bool target_clause = false;

    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const auto& t = tokens[i];
        if (t.kind == Kind::Targets) {
            if (target_clause) error(errors, t.location, "only one '<<<' clause is allowed per wave");
            target_clause = true; wave.has_explicit_targets = true;
            if (need_command) error(errors, t.location, "target clause must follow a command");
            if (t.value.empty()) {
                error(errors, t.location, "target list after '<<<' must not be empty");
                continue;
            }
            std::size_t begin = 0;
            while (begin <= t.value.size()) {
                const auto comma = t.value.find(',', begin);
                const auto end = comma == std::string::npos ? t.value.size() : comma;
                const auto name = trim(std::string_view(t.value).substr(begin, end - begin));
                if (!valid_target(name)) error(errors, t.location, "invalid or empty machine target");
                else wave.targets.push_back(name);
                if (comma == std::string::npos) break;
                begin = comma + 1;
            }
            if (i + 1 != tokens.size()) error(errors, t.location, "nothing may follow the target list");
            break;
        }
        if (t.kind == Kind::Command) {
            if (!need_command) error(errors, t.location, "missing operator between commands");
            wave.sequences.back().commands.push_back({t.value, t.location});
            need_command = false;
            continue;
        }
        if (need_command) {
            error(errors, t.location, "operator is missing a command before it");
            continue;
        }
        if (t.kind == Kind::Sequential) {
            need_command = true;
        } else if (t.kind == Kind::Parallel) {
            wave.sequences.emplace_back();
            need_command = true;
        }
    }
    if (need_command) error(errors, {line_no, line.size()}, "plan line ends with an operator");
    for (const auto& seq : wave.sequences)
        if (seq.commands.empty()) error(errors, wave.location, "parallel branch must not be empty");
    if (!wave.sequences.empty()) plan.waves.push_back(std::move(wave));
}
} // namespace

ParseResult parse(std::string_view input) {
    ParseResult result;
    std::size_t line_no = 1, offset = 0;
    while (offset <= input.size()) {
        const auto nl = input.find('\n', offset);
        const auto end = nl == std::string_view::npos ? input.size() : nl;
        const auto line = input.substr(offset, end - offset);
        const auto stripped = trim(line);
        if (!stripped.empty() && stripped.front() != '#') {
            if (stripped == "~") {
                // Explicit wave boundary; physical lines already delimit waves.
            } else if (has_unquoted_tilde(line)) {
                error(result.errors, {line_no, 1}, "'~' must appear alone on its own line");
            } else {
                parse_line(line, line_no, result.plan, result.errors);
            }
        }
        if (nl == std::string_view::npos) break;
        offset = nl + 1; ++line_no;
    }
    if (!result.errors.empty()) result.plan.waves.clear();
    return result;
}
} // namespace pulse::plan
