#include "pulse/config/config.hpp"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

namespace pulse::config {
    namespace {
        bool is_space(const char c) noexcept {
            return c == ' ' || c == '\\t' || c == '\\r';
        }

        std::string trim(const std::string_view value) {
            std::size_t first = 0;
            while (first < value.size() && is_space(value[first])) ++first;
            std::size_t last = value.size();
            while (last > first && is_space(value[last - 1])) --last;
            return std::string(value.substr(first, last - first));
        }

        bool valid_group_name(const std::string_view name) {
            if (name.empty()) return false;
            return std::ranges::all_of(name, [](const char c) {
                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                       (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
            });
        }

        bool valid_target(const std::string_view target) {
            if (target.empty() || target.front() == '-' || target.front() == '@') return false;
            if (target.find_first_of(" \\t,") != std::string_view::npos) return false;

            const auto at = target.find('@');
            if (at != std::string_view::npos) {
                if (at == 0 || at + 1 == target.size() ||
                    target.find('@', at + 1) != std::string_view::npos) {
                    return false;
                }
            }
            return true;
        }

        void add_issue(ConfigResult &result, const std::size_t line,
                       const std::size_t column, std::string message) {
            result.issues.push_back({line, column, std::move(message)});
        }
    }

    ConfigResult parse(const std::string_view input) {
        ConfigResult result;
        std::size_t current_group = static_cast<std::size_t>(-1);
        std::vector<bool> targets_seen;
        std::vector<std::size_t> group_lines;
        std::size_t line_number = 1;
        std::size_t offset = 0;

        while (offset <= input.size()) {
            const auto newline = input.find('\\n', offset);
            const auto end = newline == std::string_view::npos ? input.size() : newline;
            const auto raw_line = input.substr(offset, end - offset);
            const std::string line = trim(raw_line);
            const auto first_non_space = raw_line.find_first_not_of(" \\t\\r");
            const std::size_t column = first_non_space == std::string_view::npos
                                           ? 1 : first_non_space + 1;

            if (!line.empty() && line.front() != '#') {
                if (line.front() == '[' && line.back() == ']') {
                    const std::string_view section(line.data() + 1, line.size() - 2);
                    constexpr std::string_view prefix = "group ";
                    if (!section.starts_with(prefix)) {
                        add_issue(result, line_number, column, "expected a [group NAME] section");
                        current_group = static_cast<std::size_t>(-1);
                    } else {
                        const std::string name = trim(section.substr(prefix.size()));
                        if (!valid_group_name(name)) {
                            add_issue(result, line_number, column + 1 + prefix.size(),
                                      "invalid group name");
                            current_group = static_cast<std::size_t>(-1);
                        } else {
                            const auto duplicate = std::ranges::find_if(
                                result.config.groups, [&](const TargetGroup &group) {
                                    return group.name == name;
                                });
                            if (duplicate != result.config.groups.end()) {
                                add_issue(result, line_number, column,
                                          "duplicate group '" + name + "'");
                                current_group = static_cast<std::size_t>(-1);
                            } else {
                                result.config.groups.push_back({name, {}});
                                current_group = result.config.groups.size() - 1;
                                targets_seen.push_back(false);
                                group_lines.push_back(line_number);
                            }
                        }
                    }
                } else if (current_group == static_cast<std::size_t>(-1)) {
                    add_issue(result, line_number, column,
                              "target entries must appear inside a [group NAME] section");
                } else {
                    constexpr std::string_view key = "targets";
                    const auto equals = line.find('=');
                    if (equals == std::string::npos ||
                        trim(std::string_view(line).substr(0, equals)) != key) {
                        add_issue(result, line_number, column,
                                  "expected 'targets = destination, destination'");
                    } else if (targets_seen[current_group]) {
                        add_issue(result, line_number, column,
                                  "a group may define targets only once");
                    } else {
                        targets_seen[current_group] = true;
                        const std::string_view values(line.data() + equals + 1,
                                                      line.size() - equals - 1);
                        std::size_t begin = 0;
                        while (begin <= values.size()) {
                            const auto comma = values.find(',', begin);
                            const auto finish = comma == std::string_view::npos
                                                    ? values.size() : comma;
                            const std::string target = trim(values.substr(begin, finish - begin));
                            if (!valid_target(target)) {
                                add_issue(result, line_number, column + equals + 2 + begin,
                                          "invalid or empty SSH destination in group");
                            } else if (std::ranges::find(result.config.groups[current_group].targets,
                                                        target) != result.config.groups[current_group].targets.end()) {
                                add_issue(result, line_number, column + equals + 2 + begin,
                                          "duplicate SSH destination '" + target + "'");
                            } else {
                                result.config.groups[current_group].targets.push_back(target);
                            }
                            if (comma == std::string_view::npos) break;
                            begin = comma + 1;
                        }
                    }
                }
            }

            if (newline == std::string_view::npos) break;
            offset = newline + 1;
            ++line_number;
        }

        for (std::size_t index = 0; index < result.config.groups.size(); ++index) {
            if (result.config.groups[index].targets.empty()) {
                add_issue(result, group_lines[index], 1,
                          "group '" + result.config.groups[index].name + "' has no targets");
            }
        }
        if (!result.issues.empty()) result.config.groups.clear();
        return result;
    }
} // namespace pulse::config
