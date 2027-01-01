#include "pulse/plan/parser.hpp"
#include "pulse/plan/validator.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {

void print_usage(std::ostream& out) {
    out << "Usage: pulse check <file.pulse>\n";
}

int check_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        std::cerr << "pulse: cannot open '" << path << "'\n";
        return 2;
    }

    const std::string source{
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>()};

    if (input.bad()) {
        std::cerr << "pulse: failed while reading '" << path << "'\n";
        return 2;
    }

    const pulse::plan::ParseResult result = pulse::plan::parse(source);
    if (!result.ok()) {
        for (const auto& error : result.errors) {
            std::cerr << path << ':' << error.location.line << ':'
                      << error.location.column << ": error: "
                      << error.message << '\n';
        }
        std::cerr << "pulse: plan rejected (" << result.errors.size()
                  << " error(s)); nothing was executed\n";
        return 1;
    }

    const pulse::plan::ValidationResult validation =
        pulse::plan::validate_structure(result.plan);
    if (!validation.ok()) {
        for (const auto& issue : validation.issues) {
            std::cerr << path << ':' << issue.location.line << ':'
                      << issue.location.column << ": validation error: "
                      << issue.message << '\n';
        }
        std::cerr << "pulse: plan rejected by structural validation ("
                  << validation.issues.size() << " issue(s)); nothing was executed\n";
        return 1;
    }

    std::size_t sequence_count = 0;
    std::size_t command_count = 0;
    for (const auto& wave : result.plan.waves) {
        sequence_count += wave.sequences.size();
        for (const auto& sequence : wave.sequences) {
            command_count += sequence.commands.size();
        }
    }

    std::cout << "Plan is valid: " << path << '\n'
              << "  Waves:     " << result.plan.waves.size() << '\n'
              << "  Sequences: " << sequence_count << '\n'
              << "  Commands:  " << command_count << '\n'
              << "  Execution: not started (check only)\n";
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 3 || std::string(argv[1]) != "check") {
        print_usage(std::cerr);
        return 2;
    }

    return check_file(argv[2]);
}
