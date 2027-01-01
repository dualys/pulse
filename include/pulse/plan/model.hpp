#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace pulse::plan {
    /** Source position in the original plan file (1-based line and column). */
    struct SourceLocation {
        std::size_t line{1};
        std::size_t column{1};
    };

    /** A shell command preserved as text for the execution backend. */
    struct Command {
        std::string text;
        SourceLocation location;
    };

    /** Commands executed sequentially in one shell context. */
    struct Sequence {
        std::vector<Command> commands;
    };

    /** A wave contains parallel sequences and a shared target list. */
    struct Wave {
        std::vector<Sequence> sequences;
        std::vector<std::string> targets;
        bool has_explicit_targets{false};
        SourceLocation location;
    };

    /** Complete parsed execution plan. */
    struct ExecutionPlan {
        std::vector<Wave> waves;
    };
} // namespace pulse::plan
