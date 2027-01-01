#pragma once

#include "pulse/plan/model.hpp"

#include <string>
#include <vector>

namespace pulse::plan {
    /** A structural validation diagnostic. */
    struct ValidationIssue {
        SourceLocation location;
        std::string message;
    };

    /** Result of validating a plan's internal structure. */
    struct ValidationResult {
        std::vector<ValidationIssue> issues;

        /** Return true when no structural issues were found. */
        [[nodiscard]] bool ok() const noexcept { return issues.empty(); }
    };

    /**
     * Check internal plan invariants.
     *
     * This function checks waves, sequences, commands, and target-list consistency.
     * It does not resolve SSH hosts or groups and does not access the network.
     *
     * @param plan Parsed execution plan.
     * @return All structural validation issues.
     */
    [[nodiscard]] ValidationResult validate_structure(const ExecutionPlan &plan);
} // namespace pulse::plan
