#include "pulse/plan/parser.hpp"
#include "pulse/plan/validator.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <cxxopts.hpp>


namespace {
    void print_usage(std::ostream &out) {
        out << "Usage:\n"
                "  pulse check <file.pulse>\n"
                "  pulse --check <file.pulse>\n"
                "  pulse -c <file.pulse>\n"
                "  pulse --help\n";
    }

    int check_file(const std::string &path) {
        std::error_code status_error;
        if (std::filesystem::is_directory(path, status_error)) {
            std::cerr << "pulse: input path is a directory '" << path << "'\\n";
            return 2;
        }
        if (status_error) {
            std::cerr << "pulse: cannot inspect '" << path << "': "
                    << status_error.message() << '\\n';
            return 2;
        }

        std::ifstream input(path, std::ios::binary);
        if (!input) {
            std::cerr << "pulse: cannot open '" << path << "'\n";
            return 2;
        }

        std::string source;
        try {
            source.assign(std::istreambuf_iterator(input), std::istreambuf_iterator<char>());
        } catch (const std::ios_base::failure &) {
            std::cerr << "pulse: failed while reading '" << path << "'\n";
            return 2;
        }

        if (input.bad()) {
            std::cerr << "pulse: failed while reading '" << path << "'\n";
            return 2;
        }

        const pulse::plan::ParseResult result = pulse::plan::parse(source);
        if (!result.ok()) {
            for (const auto &[location, message]: result.errors) {
                std::cerr << path << ':' << location.line << ':'
                        << location.column << ": error: "
                        << message << '\n';
            }
            std::cerr << "pulse: plan rejected (" << result.errors.size()
                    << " error(s)); nothing was executed\n";
            return 1;
        }

        const pulse::plan::ValidationResult validation =
                pulse::plan::validate_structure(result.plan);
        if (!validation.ok()) {
            for (const auto &[location, message]: validation.issues) {
                std::cerr << path << ':' << location.line << ':'
                        << location.column << ": validation error: "
                        << message << '\n';
            }
            std::cerr << "pulse: plan rejected by structural validation ("
                    << validation.issues.size() << " issue(s)); nothing was executed\n";
            return 1;
        }
        std::size_t sequence_count = 0;
        std::size_t command_count = 0;
        for (const auto &wave: result.plan.waves) {
            sequence_count += wave.sequences.size();
            for (const auto &[commands]: wave.sequences) {
                command_count += commands.size();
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


int main(const int argc, const char **argv) {
    cxxopts::Options options("pulse", "The pulse command line interface");
    options.add_options("Verification")
            ("h,help", "Print help")
            ("c,check", "Check if the file is valid", cxxopts::value<std::string>())
            ("command", "Command to run", cxxopts::value<std::string>())
            ("file", "Plan file to check", cxxopts::value<std::string>());
    options.positional_help("check <file.pulse>");
    options.parse_positional({"command", "file"});

    try {
        const auto result = options.parse(argc, argv);
        if (result.count("help") && result.unmatched().empty()) {
            std::cout << options.help() << '\n';
            return 0;
        }
        if (!result.unmatched().empty()) {
            print_usage(std::cerr);
            return 2;
        }

        if (result.count("check") == 1 &&
                result.count("command") == 0 && result.count("file") == 0) {
            return check_file(result["check"].as<std::string>());
        }
        if (result.count("check") == 0 && result.count("command") == 1 &&
                result.count("file") == 1 && result["command"].as<std::string>() == "check") {
            return check_file(result["file"].as<std::string>());
        }
    } catch (const cxxopts::exceptions::exception &error) {
        std::cerr << "pulse: " << error.what() << '\n';
    }

    print_usage(std::cerr);
    return 2;
}
