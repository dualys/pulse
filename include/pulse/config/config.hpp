#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace pulse::config {
    /** A configuration parsing diagnostic with a 1-based source location. */
    struct ConfigIssue {
        std::size_t line{1};
        std::size_t column{1};
        std::string message;
    };

    /** A named group containing SSH destination names. */
    struct TargetGroup {
        std::string name;
        std::vector<std::string> targets;
    };

    /** Parsed Pulse target configuration. */
    struct Config {
        std::vector<TargetGroup> groups;
    };

    /** Result of parsing a Pulse configuration document. */
    struct ConfigResult {
        Config config;
        std::vector<ConfigIssue> issues;

        [[nodiscard]] bool ok() const noexcept { return issues.empty(); }
    };

    /**
     * Parse the initial Pulse configuration format.
     *
     * The format accepts one group per section:
     *   [group production]
     *   targets = web1, web2
     *
     * Group names may contain ASCII letters, digits, underscores, hyphens, and
     * periods. Targets are SSH destination names, not nested group references.
     * Blank lines and lines beginning with '#' are ignored.
     */
    [[nodiscard]] ConfigResult parse(std::string_view input);
} // namespace pulse::config
