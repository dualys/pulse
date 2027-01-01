#include "pulse/target/resolver.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace pulse::target {
    namespace {
        const config::TargetGroup *find_group(const config::Config &config,
                                              const std::string &name) {
            const auto found = std::find_if(config.groups.begin(), config.groups.end(),
                [&](const config::TargetGroup &group) { return group.name == name; });
            return found == config.groups.end() ? nullptr : &*found;
        }

        void add_issue(ResolutionResult &result, const plan::SourceLocation location,
                       std::string message) {
            result.issues.push_back({location, std::move(message)});
        }

        bool append_ssh(ResolvedWave &wave, const std::string &name,
                        ResolutionResult &result, const plan::SourceLocation location) {
            const auto duplicate = std::find_if(wave.targets.begin(), wave.targets.end(),
                [&](const ResolvedTarget &target) {
                    return target.kind == TargetKind::Ssh && target.name == name;
                });
            if (duplicate != wave.targets.end()) {
                add_issue(result, location, "duplicate target after group expansion: '" + name + "'");
                return false;
            }
            wave.targets.push_back({TargetKind::Ssh, name});
            return true;
        }
    }

    ResolutionResult resolve(const plan::ExecutionPlan &plan, const config::Config &config) {
        ResolutionResult result;
        for (std::size_t index = 0; index < plan.waves.size(); ++index) {
            const auto &wave = plan.waves[index];
            const std::size_t issues_before_wave = result.issues.size();
            ResolvedWave resolved{.location = wave.location, .targets = {}};

            if (!wave.has_explicit_targets) {
                resolved.targets.push_back({TargetKind::Local, "local"});
                result.waves.push_back(std::move(resolved));
                continue;
            }

            for (const auto &target : wave.targets) {
                if (target.empty()) {
                    add_issue(result, wave.location, "empty target cannot be resolved");
                    continue;
                }
                if (target.front() != '@') {
                    append_ssh(resolved, target, result, wave.location);
                    continue;
                }

                const std::string group_name = target.substr(1);
                const auto *group = find_group(config, group_name);
                if (group == nullptr) {
                    add_issue(result, wave.location, "unknown target group '@" + group_name + "'");
                    continue;
                }
                for (const auto &member : group->targets) {
                    append_ssh(resolved, member, result, wave.location);
                }
            }

            if (resolved.targets.empty() && result.issues.size() == issues_before_wave) {
                add_issue(result, wave.location, "wave resolves to no targets");
            }
            result.waves.push_back(std::move(resolved));
        }

        if (!result.issues.empty()) result.waves.clear();
        return result;
    }
} // namespace pulse::target
