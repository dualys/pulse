#pragma once
#include "pulse/plan/model.hpp"
#include <string>
#include <string_view>
#include <vector>

namespace pulse::plan {

/** A syntax diagnostic with a 1-based source location. */
struct ParseError {
    SourceLocation location;
    std::string message;
};

/** Result of parsing a complete plan document. */
struct ParseResult {
    ExecutionPlan plan;
    std::vector<ParseError> errors;

    /** Return true when parsing produced no errors. */
    [[nodiscard]] bool ok() const noexcept { return errors.empty(); }
};

/**
 * Parse a complete Pulse plan document.
 *
 * The parser preserves command text and does not execute commands, resolve
 * targets, open connections, or validate shell syntax. If any syntax error
 * occurs, the returned plan is cleared.
 *
 * @param input Complete UTF-8/byte input to parse.
 * @return Parsed plan and all collected syntax diagnostics.
 */
[[nodiscard]] ParseResult parse(std::string_view input);

} // namespace pulse::plan
