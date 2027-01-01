#include "pulse/plan/validator.hpp"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <utility>

namespace pulse::plan {
namespace {

bool is_blank(std::string_view value) {
    return std::all_of(value.begin(), value.end(), [](char c) {
        const auto u = static_cast<unsigned char>(c);
        return std::isspace(u) != 0;
    });
}

void add_issue(ValidationResult& result, SourceLocation location,
               std::string message) {
    result.issues.push_back({location, std::move(message)});
}

} // namespace

ValidationResult validate_structure(const ExecutionPlan& plan) {
    ValidationResult result;

    if (plan.waves.empty()) {
        add_issue(result, {1, 1}, "plan contains no executable waves");
        return result;
    }

    for (std::size_t wave_index = 0; wave_index < plan.waves.size(); ++wave_index) {
        const Wave& wave = plan.waves[wave_index];
        const std::string wave_label = "wave " + std::to_string(wave_index + 1);

        if (wave.sequences.empty()) {
            add_issue(result, wave.location,
                      wave_label + " contains no sequences");
        }

        if (wave.has_explicit_targets && wave.targets.empty()) {
            add_issue(result, wave.location,
                      wave_label + " declares targets but has an empty target list");
        }
        if (!wave.has_explicit_targets && !wave.targets.empty()) {
            add_issue(result, wave.location,
                      wave_label + " has targets without an explicit target clause");
        }

        for (std::size_t i = 0; i < wave.targets.size(); ++i) {
            if (wave.targets[i].empty()) {
                add_issue(result, wave.location,
                          wave_label + " contains an empty target");
            }
            if (std::find(wave.targets.begin(), wave.targets.begin() +
                          static_cast<std::ptrdiff_t>(i), wave.targets[i]) !=
                wave.targets.begin() + static_cast<std::ptrdiff_t>(i)) {
                add_issue(result, wave.location,
                          wave_label + " contains duplicate target '" +
                          wave.targets[i] + "'");
            }
        }

        for (std::size_t sequence_index = 0;
             sequence_index < wave.sequences.size(); ++sequence_index) {
            const Sequence& sequence = wave.sequences[sequence_index];
            const std::string sequence_label =
                wave_label + ", sequence " + std::to_string(sequence_index + 1);

            if (sequence.commands.empty()) {
                add_issue(result, wave.location,
                          sequence_label + " contains no commands");
                continue;
            }

            for (const Command& command : sequence.commands) {
                if (is_blank(command.text)) {
                    add_issue(result, command.location,
                              sequence_label + " contains an empty command");
                }
            }
        }
    }

    return result;
}

} // namespace pulse::plan
