// SPDX-License-Identifier: GPL-3.0-only
/*
 *  src/common.cpp
 *
 *  Copyright (C) Emily <info@emy.sh>
 */

module;
#include <cstdint>
#include <charconv>
#include <cstddef>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
#include <algorithm>
export module brother_laser.common;
export namespace brother_laser::common {

constexpr std::string_view CRLF = "\r\n";
constexpr auto FORM_FEED        = std::byte {0x0C};
constexpr auto SPACE            = std::byte {' '};

template<class ByteIterator>
[[nodiscard]] auto bytes_to_string(ByteIterator first, ByteIterator last) -> std::string {
    std::string value;

    std::ranges::transform(first, last, std::back_inserter(value), [](std::byte byte) -> char {
        return static_cast<char>(std::to_integer<unsigned char>(byte));
    });

    return value;
}

[[nodiscard]] auto trim(std::string_view value) -> std::string_view {
    const auto first = value.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }

    value.remove_prefix(first);
    return value.substr(0, value.find_last_not_of(" \t") + 1);
}

[[nodiscard]] auto split(std::string_view text, std::string_view delimiter) -> std::vector<std::string_view> {
    std::vector<std::string_view> parts;

    for (const auto part : std::views::split(text, delimiter)) {
        parts.emplace_back(part.begin(), part.end());
    }

    return parts;
}

[[nodiscard]] auto split_once(std::string_view text, std::string_view delimiter)
    -> std::optional<std::pair<std::string_view, std::string_view>> {
    const auto match = std::ranges::search(text, delimiter);
    if (match.empty()) {
        return std::nullopt;
    }

    return std::pair {
        std::string_view(text.begin(), match.begin()),
        std::string_view(match.end(), text.end()),
    };
}

[[nodiscard]] auto parse_uint32(std::string_view value) -> std::optional<std::uint32_t> {
    constexpr auto max_digits = static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::digits10) + 1;
    if (value.empty() || value.size() > max_digits) {
        return std::nullopt;
    }

    std::uint32_t number {};
    const auto [end, error] = std::from_chars(value.begin(), value.end(), number);
    if (error != std::errc {} || end != value.end()) {
        return std::nullopt;
    }

    return number;
}

enum class DeviceError : std::uint8_t {
    OpenFailed,
    ReadFailed,
    WriteFailed,
};

template<class... Ts>
struct overloaded : Ts... {
    using Ts::operator()...;
};
template<class... Ts>
overloaded(Ts...) -> overloaded<Ts...>;

} // namespace brother_laser::common