#if __has_include("pulse/config/loader.hpp")

#include "pulse/config/loader.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <system_error>

namespace {
    class HomeGuard {
    public:
        HomeGuard() {
            if (const char *home = std::getenv("HOME")) {
                previous_home_ = home;
            }
        }

        ~HomeGuard() {
            if (previous_home_) {
                setenv("HOME", previous_home_->c_str(), 1);
            } else {
                unsetenv("HOME");
            }
        }

        bool set(const std::optional<std::filesystem::path> &home) const {
            return home ? setenv("HOME", home->c_str(), 1) == 0 : unsetenv("HOME") == 0;
        }

    private:
        std::optional<std::string> previous_home_;
    };

    void write_file(const std::filesystem::path &path, const std::string &contents) {
        std::ofstream output(path, std::ios::binary);
        output << contents;
        if (!output) {
            std::cerr << "FAIL: could not write test file " << path << '\n';
            std::exit(EXIT_FAILURE);
        }
    }
}

int main() {
    std::size_t failures = 0;
    const auto require = [&](const bool condition, const char *description) {
        if (!condition) {
            std::cerr << "FAIL: " << description << '\n';
            ++failures;
        }
    };

    const auto unique_part = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
                      ("pulse config loader tests " + std::to_string(unique_part));
    std::filesystem::create_directories(root);
    const auto spaced_directory = root / "configuration files with spaces";
    const auto home = root / "isolated home";
    std::filesystem::create_directories(spaced_directory);
    std::filesystem::create_directories(home);

    const auto valid_file = spaced_directory / "valid config.conf";
    write_file(valid_file,
               "[group production]\n"
               "targets = deploy@web1, admin@[2001:db8::1]\n"
               "[group staging]\n"
               "targets = web2\n");
    const auto valid = pulse::config::load(std::optional<std::filesystem::path>{valid_file});
    require(valid.ok(), "valid explicit configuration loads");
    require(valid.config.groups.size() == 2 &&
            valid.config.groups[0].name == "production" &&
            valid.config.groups[0].targets.size() == 2 &&
            valid.config.groups[1].name == "staging",
            "user-qualified and IPv6 destinations are retained");

    const auto missing_file = root / "missing.conf";
    const auto missing = pulse::config::load(std::optional<std::filesystem::path>{missing_file});
    require(!missing.ok(), "missing explicit configuration is an error");
    require(missing.config.groups.empty(), "missing configuration exposes no groups");

    const auto empty_file = root / "empty.conf";
    write_file(empty_file, "");
    const auto empty = pulse::config::load(std::optional<std::filesystem::path>{empty_file});
    require(empty.ok(), "empty explicit configuration is valid");
    require(empty.config.groups.empty(), "empty configuration contains no groups");

    const auto malformed_file = root / "malformed.conf";
    write_file(malformed_file, "[group invalid]\ntargets = web1,,web2\n");
    const auto malformed = pulse::config::load(std::optional<std::filesystem::path>{malformed_file});
    require(!malformed.ok(), "malformed configuration is rejected");
    require(malformed.config.groups.empty(), "malformed configuration exposes no partial groups");

    const auto duplicate_group_file = root / "duplicate-group.conf";
    write_file(duplicate_group_file,
               "[group production]\ntargets = web1\n"
               "[group production]\ntargets = web2\n");
    require(!pulse::config::load(std::optional<std::filesystem::path>{duplicate_group_file}).ok(),
            "duplicate group names are rejected");

    const auto duplicate_target_file = root / "duplicate-target.conf";
    write_file(duplicate_target_file, "[group production]\ntargets = web1, web1\n");
    require(!pulse::config::load(std::optional<std::filesystem::path>{duplicate_target_file}).ok(),
            "duplicate target declarations are rejected");

    const auto invalid_destination_file = root / "invalid-destination.conf";
    write_file(invalid_destination_file, "[group production]\ntargets = user@@web1\n");
    require(!pulse::config::load(std::optional<std::filesystem::path>{invalid_destination_file}).ok(),
            "invalid SSH destinations are rejected");

    const auto directory_result = pulse::config::load(
        std::optional<std::filesystem::path>{spaced_directory});
    require(!directory_result.ok(), "a directory supplied as an explicit file is rejected");

    const auto crlf_file = root / "crlf.conf";
    write_file(crlf_file,
               "[group windows]\r\n"
               "targets = user@host\r\n");
    const auto crlf = pulse::config::load(std::optional<std::filesystem::path>{crlf_file});
    require(crlf.ok(), "CRLF configuration loads");
    require(crlf.config.groups.size() == 1, "CRLF group declaration is preserved");

    const auto unreadable_file = root / "unreadable.conf";
    write_file(unreadable_file, "[group production]\ntargets = web1\n");
    std::error_code permission_error;
    std::filesystem::permissions(unreadable_file, std::filesystem::perms::none,
                                 std::filesystem::perm_options::replace, permission_error);
    if (permission_error) {
        require(false, "permissions can be set for the unreadable-file check");
    } else {
        std::ifstream permission_probe(unreadable_file);
        if (permission_probe) {
            std::cout << "SKIP: unreadable-file behavior cannot be tested with current privileges\n";
        } else {
            require(!pulse::config::load(std::optional<std::filesystem::path>{unreadable_file}).ok(),
                    "an unreadable explicit configuration is an error");
        }
    }
    std::filesystem::permissions(unreadable_file, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace, permission_error);

    const HomeGuard home_guard;
    require(home_guard.set(home), "isolated HOME can be configured");
    const auto missing_default = pulse::config::load(std::nullopt);
    require(missing_default.ok(), "missing default configuration yields an empty configuration");
    require(missing_default.config.groups.empty(), "missing default configuration has no groups");

    const auto default_directory = home / ".config" / "pulse";
    std::filesystem::create_directories(default_directory);
    write_file(default_directory / "config",
               "[group default]\ntargets = default-host\n");
    const auto existing_default = pulse::config::load(std::nullopt);
    require(existing_default.ok(), "existing default configuration loads");
    require(existing_default.config.groups.size() == 1 &&
            existing_default.config.groups[0].name == "default",
            "default configuration is loaded from the documented location");

    require(home_guard.set(std::nullopt), "HOME can be removed for its missing-variable check");
    require(!pulse::config::load(std::nullopt).ok(), "missing HOME is an error for default loading");
    require(home_guard.set(std::filesystem::path{}), "HOME can be set to an empty value");
    require(!pulse::config::load(std::nullopt).ok(), "empty HOME is an error for default loading");

    const auto home_is_file = root / "home-is-file";
    write_file(home_is_file, "not a directory\n");
    require(home_guard.set(home_is_file), "HOME can be set to an invalid path");
    require(!pulse::config::load(std::nullopt).ok(), "a non-directory HOME is rejected");
    require(pulse::config::load(std::optional<std::filesystem::path>{valid_file}).ok(),
            "an explicit configuration does not depend on HOME");

    const auto home_with_file_component = root / "home with file component";
    std::filesystem::create_directories(home_with_file_component);
    write_file(home_with_file_component / ".config", "not a directory\n");
    require(home_guard.set(home_with_file_component), "HOME with a file component can be configured");
    require(!pulse::config::load(std::nullopt).ok(),
            "a non-directory default configuration path component is rejected");

    const auto inaccessible_home = root / "inaccessible home";
    std::filesystem::create_directories(inaccessible_home);
    std::filesystem::permissions(inaccessible_home, std::filesystem::perms::none,
                                 std::filesystem::perm_options::replace, permission_error);
    if (permission_error) {
        require(false, "permissions can be set for the inaccessible-home check");
    } else {
        std::error_code access_error;
        std::filesystem::directory_iterator access_probe(inaccessible_home, access_error);
        (void)access_probe;
        if (!access_error) {
            std::cout << "SKIP: inaccessible-home behavior cannot be tested with current privileges\n";
        } else {
            require(home_guard.set(inaccessible_home), "HOME can be set to an inaccessible directory");
            require(!pulse::config::load(std::nullopt).ok(), "an inaccessible HOME is rejected");
        }
    }
    std::filesystem::permissions(inaccessible_home, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace, permission_error);

    std::error_code cleanup_error;
    std::filesystem::remove_all(root, cleanup_error);
    require(!cleanup_error, "temporary configuration fixtures are removed");

    if (failures != 0) {
        std::cerr << failures << " configuration loader test(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All configuration loader tests passed.\n";
    return EXIT_SUCCESS;
}

#else

#include <cstdlib>
#include <iostream>

int main() {
    std::cerr << "BLOCKED: expected public API pulse/config/loader.hpp is not implemented; "
                 "see tests/README.md for the test contract.\n";
    return EXIT_FAILURE;
}

#endif