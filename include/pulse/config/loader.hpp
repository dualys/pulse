#pragma once

#include "pulse/config/config.hpp"

#include <filesystem>
#include <optional>

namespace pulse::config {
    /**
     * Load a configuration file, or the user's default configuration when no
     * path is supplied. The default path is $HOME/.config/pulse/config.
     *
     * A missing default file is an empty configuration. Explicitly requested
     * files and invalid or inaccessible HOME directories are errors.
     */
    [[nodiscard]] ConfigResult load(std::optional<std::filesystem::path> path);
} // namespace pulse::config