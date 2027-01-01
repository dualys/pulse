#pragma once

#include <cstddef>
#include <string_view>

namespace pulse::internal {
    constexpr bool is_ascii_alphanumeric(const char c) noexcept {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9');
    }

    constexpr bool is_hex_digit(const char c) noexcept {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
               (c >= 'A' && c <= 'F');
    }

    constexpr bool is_valid_group_name(const std::string_view name) noexcept {
        if (name.empty()) return false;
        for (const char c : name) {
            if (!is_ascii_alphanumeric(c) && c != '_' && c != '-' && c != '.') return false;
        }
        return true;
    }

    constexpr bool is_valid_ssh_destination(const std::string_view target) noexcept {
        if (target.empty() || target.front() == '-') return false;

        const auto first_at = target.find('@');
        if (first_at != std::string_view::npos &&
            target.find('@', first_at + 1) != std::string_view::npos) {
            return false;
        }

        const std::string_view host = first_at == std::string_view::npos
                                          ? target : target.substr(first_at + 1);
        if (host.empty()) return false;

        if (first_at != std::string_view::npos) {
            const auto user = target.substr(0, first_at);
            if (user.empty()) return false;
            for (const char c : user) {
                if (!is_ascii_alphanumeric(c) && c != '_' && c != '-') return false;
            }
        }

        if (host.front() == '[') {
            if (host.size() < 3 || host.back() != ']') return false;
            for (std::size_t index = 1; index + 1 < host.size(); ++index) {
                const char c = host[index];
                if (!is_hex_digit(c) && c != ':' && c != '.') return false;
            }
            return host.find(':') != std::string_view::npos &&
                   host.find('[', 1) == std::string_view::npos &&
                   host.find(']') == host.size() - 1;
        }

        if (host.find('[') != std::string_view::npos ||
            host.find(']') != std::string_view::npos) {
            return false;
        }

        for (const char c : host) {
            if (!is_ascii_alphanumeric(c) && c != '_' && c != '-' && c != '.') return false;
        }
        return true;
    }

    constexpr bool is_valid_plan_target(const std::string_view target) noexcept {
        if (target.empty() || target.front() == '-') return false;
        if (target.front() != '@') return is_valid_ssh_destination(target);
        return is_valid_group_name(target.substr(1));
    }
} // namespace pulse::internal