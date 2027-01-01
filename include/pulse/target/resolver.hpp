#pragma once

#include "pulse/config/config.hpp"
#include "pulse/plan/model.hpp"

#include <string>
#include <vector>

namespace pulse::target {
    enum class TargetKind {
        Local,
        Ssh
    };

    /** A target after Pulse group expansion. */
    struct ResolvedTarget {
        TargetKind kind{TargetKind::Local};
        std::string name;
    };

    /** Resolved destinations for one execution wave. */
    struct ResolvedWave {
        plan::SourceLocation location;
        std::vector<ResolvedTarget> targets;
    };

    /** A target resolution diagnostic. */
    struct ResolutionIssue {
        plan::SourceLocation location;
        std::string message;
    };

    /** Result of resolving every wave in a plan. */
    struct ResolutionResult {
        std::vector<ResolvedWave> waves;
        std::vector<ResolutionIssue> issues;

        [[nodiscard]] bool ok() const noexcept { return issues.empty(); }
    };

    /**
     * Expand Pulse groups and classify direct destinations.
     *
     * Waves without an explicit target clause resolve to one local target.
     * Explicit SSH destinations are preserved as SSH targets. A target beginning
     * with '@' must name a group in the supplied configuration. Duplicate
     * destinations after expansion are rejected. This function performs no
     * DNS lookup, SSH configuration lookup, network access, or connection.
     */
    [[nodiscard]] ResolutionResult resolve(const plan::ExecutionPlan &plan,
                                           const config::Config &config);
} // namespace pulse::target
