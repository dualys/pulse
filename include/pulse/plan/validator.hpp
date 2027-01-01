#pragma once

#include "pulse/plan/model.hpp"

#include <string>
#include <vector>

namespace pulse::plan {

struct ValidationIssue {
    SourceLocation location;
    std::string message;
};

struct ValidationResult {
    std::vector<ValidationIssue> issues;

    [[nodiscard]] bool ok() const noexcept { return issues.empty(); }
};

// Checks internal plan invariants only. It does not resolve SSH hosts or groups.
[[nodiscard]] ValidationResult validate_structure(const ExecutionPlan& plan);

} // namespace pulse::plan
