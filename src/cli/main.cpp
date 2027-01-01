#include "pulse/config/loader.hpp"
#include "pulse/plan/parser.hpp"
#include "pulse/plan/validator.hpp"
#include "pulse/target/resolver.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>
#include <cxxopts.hpp>


namespace {
    void print_usage(std::ostream &out) {
        out << "Usage:\n"
                "  pulse check <file.pulse>\n"
                "      [--config <file>]\n"
                "  pulse --check <file.pulse>\n"
                "  pulse -c <file.pulse>\n"
                "  pulse --help\n";
    }

    int check_file(const std::string &path,
                   const std::optional<std::filesystem::path> &config_path) {
        std::error_code status_error;
        if (std::filesystem::is_directory(path, status_error)) {
            std::cerr << "pulse: input path is a directory '" << path << "'\n";
            return 2;
        }
        if (status_error) {
            std::cerr << "pulse: cannot open '" << path << "': "
                    << status_error.message() << '\n';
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

        const pulse::config::ConfigResult configuration = pulse::config::load(config_path);
        if (!configuration.ok()) {
            std::string config_label = "default configuration";
            if (config_path) {
                config_label = config_path->string();
            } else if (const char *home = std::getenv("HOME")) {
                if (*home != '\0') {
                    config_label = (std::filesystem::path(home) / ".config" / "pulse" /
                                    "config").string();
                }
            }
            for (const auto &issue : configuration.issues) {
                std::cerr << "pulse: config '" << config_label << "':" << issue.line << ':'
                          << issue.column << ": " << issue.message << '\n';
            }
            return 2;
        }

        const pulse::target::ResolutionResult resolution =
            pulse::target::resolve(result.plan, configuration.config);
        if (!resolution.ok()) {
            for (const auto &[location, message] : resolution.issues) {
                std::cerr << path << ':' << location.line << ':' << location.column
                          << ": target resolution error: " << message << '\n';
            }
            std::cerr << "pulse: target resolution rejected (" << resolution.issues.size()
                      << " issue(s)); nothing was executed\n";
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
            ("config", "Configuration file (default: $HOME/.config/pulse/config)",
             cxxopts::value<std::vector<std::string>>())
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

        const auto run_check = [&](const std::string &plan_path) {
            std::optional<std::filesystem::path> config_path;
            if (result.count("config") != 0) {
                const auto config_values = result["config"].as<std::vector<std::string>>();
                if (config_values.size() > 1) {
                    std::cerr << "pulse: duplicate --config option\n";
                    return 2;
                }
                if (config_values.empty() || config_values.front().empty()) {
                    std::cerr << "pulse: configuration path is empty\n";
                    return 2;
                }
                config_path = std::filesystem::path(config_values.front());
            }
            return check_file(plan_path, config_path);
        };

        if (result.count("check") == 1 &&
                result.count("command") == 0 && result.count("file") == 0) {
            return run_check(result["check"].as<std::string>());
        }
        if (result.count("check") == 0 && result.count("command") == 1 &&
                result.count("file") == 1 && result["command"].as<std::string>() == "check") {
            return run_check(result["file"].as<std::string>());
        }
    } catch (const cxxopts::exceptions::exception &error) {
        const std::string message = error.what();
        if (message.find("config") != std::string::npos &&
                (message.find("argument") != std::string::npos ||
                 message.find("value") != std::string::npos)) {
            std::cerr << "pulse: --config requires a value\n";
        } else if (message.find("config") != std::string::npos &&
                   (message.find("multiple") != std::string::npos ||
                    message.find("twice") != std::string::npos ||
                    message.find("duplicate") != std::string::npos)) {
            std::cerr << "pulse: duplicate --config option\n";
        } else {
            std::cerr << "pulse: " << message << '\n';
        }
        print_usage(std::cerr);
        return 2;
    }

    print_usage(std::cerr);
    return 2;
}
