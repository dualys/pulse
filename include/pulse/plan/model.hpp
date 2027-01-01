#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace pulse::plan {
struct SourceLocation { std::size_t line{1}; std::size_t column{1}; };
struct Command { std::string text; SourceLocation location; };
struct Sequence { std::vector<Command> commands; };
struct Wave {
    std::vector<Sequence> sequences;
    std::vector<std::string> targets;
    bool has_explicit_targets{false};
    SourceLocation location;
};
struct ExecutionPlan { std::vector<Wave> waves; };
} // namespace pulse::plan
