#include "pulse/config/loader.hpp"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>

namespace pulse::config {
    namespace {
        ConfigResult failure(std::string message) {
            ConfigResult result;
            result.issues.push_back({1, 1, std::move(message)});
            return result;
        }

        std::string filesystem_error_message(const std::string &operation,
                                             const std::filesystem::path &path,
                                             const std::error_code &error) {
            return operation + " '" + path.string() + "': " + error.message();
        }

        bool directory_is_accessible(const std::filesystem::path &path,
                                     std::error_code &error) {
            std::filesystem::directory_iterator entries(path, error);
            (void)entries;
            return !error;
        }
    }

    ConfigResult load(std::optional<std::filesystem::path> path) {
        const bool uses_default = !path.has_value();
        std::filesystem::path config_path;

        if (path) {
            if (path->empty()) {
                return failure("configuration path is empty");
            }
            config_path = std::move(*path);
        } else {
            const char *home_value = std::getenv("HOME");
            if (home_value == nullptr || *home_value == '\0') {
                return failure("HOME must be set to an accessible directory");
            }

            const std::filesystem::path home(home_value);
            std::error_code error;
            const auto home_status = std::filesystem::status(home, error);
            if (error) {
                return failure(filesystem_error_message("cannot inspect HOME", home, error));
            }
            if (!std::filesystem::is_directory(home_status)) {
                return failure("HOME is not a directory: '" + home.string() + "'");
            }
            if (!directory_is_accessible(home, error)) {
                return failure(filesystem_error_message("cannot access HOME", home, error));
            }

            config_path = home / ".config" / "pulse" / "config";
            const auto config_directory = config_path.parent_path();
            const auto home_config_directory = config_directory.parent_path();
            for (const auto &directory : {home_config_directory, config_directory}) {
                const auto directory_status = std::filesystem::status(directory, error);
                if (error == std::errc::no_such_file_or_directory) {
                    return {};
                }
                if (error) {
                    return failure(filesystem_error_message(
                        "cannot inspect default configuration directory", directory, error));
                }
                if (!std::filesystem::exists(directory_status)) {
                    return {};
                }
                if (!std::filesystem::is_directory(directory_status)) {
                    return failure("default configuration path component is not a directory: '" +
                                   directory.string() + "'");
                }
                if (!directory_is_accessible(directory, error)) {
                    return failure(filesystem_error_message(
                        "cannot access default configuration directory", directory, error));
                }
            }
        }

        std::error_code status_error;
        const auto status = std::filesystem::status(config_path, status_error);
        if (uses_default && status_error == std::errc::no_such_file_or_directory) {
            return {};
        }
        if (status_error) {
            return failure(filesystem_error_message(
                "cannot inspect configuration file", config_path, status_error));
        }
        if (!std::filesystem::exists(status)) {
            if (uses_default) {
                return {};
            }
            return failure("configuration file does not exist: '" + config_path.string() + "'");
        }
        if (!std::filesystem::is_regular_file(status)) {
            return failure("configuration path is not a regular file: '" +
                           config_path.string() + "'");
        }

        std::ifstream input(config_path, std::ios::binary);
        if (!input) {
            return failure("cannot read configuration file '" + config_path.string() + "'");
        }

        const std::string contents{std::istreambuf_iterator<char>(input),
                                   std::istreambuf_iterator<char>()};
        if (input.bad()) {
            return failure("failed while reading configuration file '" +
                           config_path.string() + "'");
        }

        ConfigResult result = parse(contents);
        if (!result.ok()) {
            result.config.groups.clear();
        }
        return result;
    }
} // namespace pulse::config