#pragma once
#include "pulse/plan/model.hpp"
#include <string>
#include <string_view>
#include <vector>

namespace pulse::plan {
struct ParseError { SourceLocation location; std::string message; };
struct ParseResult {
    ExecutionPlan plan;
    std::vector<ParseError> errors;
    [[nodiscard]] bool ok() const noexcept { return errors.empty(); }
};
// Parses the complete document. It never executes commands or resolves hosts.
[[nodiscard]] ParseResult parse(std::string_view input);
} // namespace pulse::plan
