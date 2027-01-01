#include "pulse/plan/validator.hpp"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <string_view>
#include <utility>

namespace pulse::plan {
    namespace {
        bool is_blank(std::string_view value) {
            return std::all_of(value.begin(), value.end(), [](const char c) {
                const auto u = static_cast<unsigned char>(c);
                return std::isspace(u) != 0;
            });
        }

        void add_issue(ValidationResult &result, const SourceLocation location,
                       std::string message) {
            result.issues.push_back({.location = location, .message = std::move(message)});
        }
    } // namespace

    ValidationResult validate_structure(const ExecutionPlan &plan) {
        ValidationResult result;
        if (plan.waves.empty()) {
            add_issue(result, {.line = 1, .column = 1}, "plan contains no executable waves");
            return result;
        }

        for (std::size_t wave_index = 0; wave_index < plan.waves.size(); ++wave_index) {
            const auto &[sequences, targets, has_explicit_targets, location] = plan.waves[wave_index];
            const std::string wave_label = "wave " + std::to_string(wave_index + 1);
            if (sequences.empty()) {
                add_issue(result, location,
                          wave_label + " contains no sequences");
            }
            if (has_explicit_targets && targets.empty()) {
                add_issue(result, location,
                          wave_label + " declares targets but has an empty target list");
            }
            if (!has_explicit_targets && !targets.empty()) {
                add_issue(result, location,
                          wave_label + " has targets without an explicit target clause");
            }

            for (std::size_t i = 0; i < targets.size(); ++i) {
                if (targets[i].empty()) {
                    add_issue(result, location,
                              wave_label + " contains an empty target");
                }
                if (std::find(targets.begin(), targets.begin() +
                                               static_cast<std::ptrdiff_t>(i), targets[i]) !=
                    targets.begin() + static_cast<std::ptrdiff_t>(i)) {
                    add_issue(result, location,
                              wave_label + " contains duplicate target '" +
                              targets[i] + "'");
                }
            }

            for (std::size_t sequence_index = 0;
                 sequence_index < sequences.size(); ++sequence_index) {
                const auto &[commands] = sequences[sequence_index];
                const std::string sequence_label =
                        wave_label + ", sequence " + std::to_string(sequence_index + 1);

                if (commands.empty()) {
                    add_issue(result, location,
                              sequence_label + " contains no commands");
                    continue;
                }

                for (const auto &[text, location]: commands) {
                    if (is_blank(text)) {
                        add_issue(result, location,
                                  sequence_label + " contains an empty command");
                    }
                }
            }
        }
        return result;
    }
} // namespace pulse::plan
