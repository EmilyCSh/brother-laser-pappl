// SPDX-License-Identifier: GPL-3.0-only
/*
 *  src/pjl.cpp
 *
 *  Copyright (C) Emily <info@emy.sh>
 */

module;
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
export module brother_laser.pjl;
import brother_laser.common;

export namespace brother_laser::pjl {

constexpr std::string_view UEL     = "\033%-12345X@PJL\r\n";
constexpr std::string_view PJL_PRE = "@PJL";

struct ResponseEcho {
    std::string value;
};

struct ResponseVariable {
    enum class Type { DefaultInquire, UserInquire, Unknown } type = Type::Unknown;

    std::string name;
    std::optional<std::string> value;
};

struct ResponseInfo {
    std::string name;
    std::optional<std::vector<std::string>> values;
};

struct Ustatus {
    enum class Type { Device, JobStart, JobEnd, Page, Timed, Unknown } type = Type::Unknown;

    std::optional<std::uint32_t> code;
    std::optional<std::string> message;
    std::optional<bool> online;
    std::optional<std::uint32_t> page;
};

using Response = std::variant<ResponseEcho, ResponseVariable, ResponseInfo, Ustatus>;

[[nodiscard]] auto build_command(std::span<const std::string_view> commands) -> std::string {
    std::string result(UEL);

    for (const auto command : commands) {
        result.append(PJL_PRE).append(" ").append(command).append(common::CRLF);
    }

    result.append(UEL);
    return result;
}

[[nodiscard]] auto build_command(std::initializer_list<std::string_view> commands) -> std::string {
    return build_command(std::span<const std::string_view>(commands));
}

[[nodiscard]] auto build_command(std::string_view command) -> std::string {
    return build_command({command});
}

class Parser {
private:
    std::vector<std::byte> m_buffer;

public:
    [[nodiscard]] auto feed(std::span<const std::byte> data) -> std::vector<Response> {
        m_buffer.insert(m_buffer.end(), data.begin(), data.end());

        std::vector<Response> responses;

        for (const auto& [type, payload] : extract_raw_messages()) {
            if (payload.empty()) {
                continue;
            }

            std::optional<Response> response;

            if (type == "ECHO") {
                response = ResponseEcho {.value = std::string(common::trim(payload))};
            } else if (type == "INQUIRE") {
                response = parse_variable(payload, ResponseVariable::Type::UserInquire);
            } else if (type == "DINQUIRE") {
                response = parse_variable(payload, ResponseVariable::Type::DefaultInquire);
            } else if (type == "INFO") {
                response = parse_info(payload);
            } else if (type == "USTATUS") {
                response = parse_ustatus(payload);
            }

            if (response.has_value()) {
                responses.emplace_back(std::move(response).value());
            }
        }

        return responses;
    }

private:
    auto extract_raw_messages() -> std::vector<std::pair<std::string, std::string>> {
        // The PJL format consists of messages that start with the PJL_PRE sequence,
        // followed by a space, the message type, optional payload, and ending with a form feed character.

        std::vector<std::pair<std::string, std::string>> raw_messages;

        while (!m_buffer.empty()) {
            // Find the start of the next PJL message aka the PJL_PRE sequence
            const auto prefix = std::ranges::search(m_buffer, std::as_bytes(std::span(PJL_PRE)));

            // If no PJL_PRE sequence is found, we can't extract a message
            if (prefix.begin() == m_buffer.end()) {
                break;
            }

            // If the PJL_PRE sequence is not at the start of the buffer, discard everything before it
            if (prefix.begin() != m_buffer.begin()) {
                m_buffer.erase(m_buffer.begin(), prefix.begin());
                continue;
            }

            // Find the end of the PJL_PRE sequence to determine where the message type begins
            const auto after_prefix = std::ranges::subrange(prefix.end(), m_buffer.end());
            if (after_prefix.empty()) {
                break;
            }

            // Ensure the PJL_PRE sequence is followed by a space character
            if (after_prefix.front() != common::SPACE) {
                m_buffer.erase(m_buffer.begin(), prefix.end());
                continue;
            }

            // Find the end of the PJL message aka the form feed character
            const auto frame_end = std::ranges::find(m_buffer, common::FORM_FEED);
            if (frame_end == m_buffer.end()) {
                break;
            }

            // Determine the beginning of the message type, which comes immediately after the PJL_PRE sequence
            const auto type_begin = std::ranges::next(prefix.end());
            // Find the end of the message type, which is delimited by a space character
            const auto type_end = std::ranges::find(type_begin, frame_end, common::SPACE);

            // Only consider valid message types that are non-empty and properly delimited by a space character
            if (type_end != type_begin && type_end != frame_end) {
                // Determine the beginning of the message data, which comes immediately after the message type
                const auto data_begin = std::ranges::next(type_end);
                auto data             = common::bytes_to_string(data_begin, frame_end);

                // Every message payload must be terminated by CRLF, which is stripped here
                if (data.ends_with(common::CRLF)) {
                    data.resize(data.size() - common::CRLF.size());
                    raw_messages.emplace_back(common::bytes_to_string(type_begin, type_end), std::move(data));
                }
            }

            // Erase the processed PJL message from the buffer to prepare for the next iteration
            m_buffer.erase(m_buffer.begin(), std::ranges::next(frame_end));
        }

        return raw_messages;
    }

    [[nodiscard]] static auto parse_variable(std::string_view response, ResponseVariable::Type type)
        -> std::optional<Response> {
        // Parse a variable response of the form "name<CRLF>value"

        const auto lines = common::split(response, common::CRLF);
        if (lines.size() != 2 || lines.front().empty()) {
            return std::nullopt;
        }

        const auto value = common::trim(lines.back());

        return ResponseVariable {
            .type  = type,
            .name  = std::string(lines.front()),
            .value = value == "\"?\"" ? std::nullopt : std::optional<std::string>(std::string(value)),
        };
    }

    [[nodiscard]] static auto parse_info(std::string_view response) -> std::optional<Response> {
        // Parse an info response of the form "category<CRLF>value1<CRLF>value2<CRLF>..."

        const auto lines = common::split(response, common::CRLF);
        if (lines.size() < 2 || lines.front().empty()) {
            return std::nullopt;
        }

        // Skip the first line, which contains the category name, to get the value lines
        const auto value_lines = std::span(lines).subspan(1);
        std::optional<std::vector<std::string>> values;

        // A "?" means the category has no known values
        if (value_lines.size() != 1 || value_lines.front() != "?") {
            values.emplace();

            for (const auto line : value_lines) {
                const auto value = common::trim(line);

                if (!value.empty()) {
                    values->emplace_back(value);
                }
            }
        }

        return ResponseInfo {
            .name   = std::string(lines.front()),
            .values = std::move(values),
        };
    }

    [[nodiscard]] static auto parse_ustatus_type(std::string_view type_name, std::span<const std::string_view>& fields)
        -> std::optional<Ustatus::Type> {
        if (type_name == "DEVICE") {
            return Ustatus::Type::Device;
        }

        if (type_name == "TIMED") {
            return Ustatus::Type::Timed;
        }

        if (type_name == "PAGE") {
            return Ustatus::Type::Page;
        }

        if (type_name != "JOB") {
            return std::nullopt;
        }

        // For JOB types, the first field should indicate the state (START or END)
        if (fields.empty()) {
            return std::nullopt;
        }

        const auto state = fields.front();
        fields           = fields.subspan(1);

        if (state == "START") {
            return Ustatus::Type::JobStart;
        }
        if (state == "END") {
            return Ustatus::Type::JobEnd;
        }

        return std::nullopt;
    }

    static auto parse_ustatus_field(Ustatus& parsed_response, Ustatus::Type type, std::string_view line) -> void {
        // Parse a single line of the USTATUS response based on the type and field name

        parsed_response.type = type;

        // For PAGE types lines without '=' carry the page number
        const auto field = common::split_once(line, "=");
        if (!field.has_value()) {
            if (type == Ustatus::Type::Page) {
                parsed_response.page = common::parse_uint32(line);
            }

            return;
        }

        const auto name  = common::trim(field.value().first);
        const auto value = common::trim(field.value().second);

        if (name == "CODE") {
            parsed_response.code = common::parse_uint32(value);
        } else if (name == "DISPLAY" || name == "NAME") {
            parsed_response.message = value;
        } else if (name == "ONLINE") {
            if (value == "TRUE") {
                parsed_response.online = true;
            } else if (value == "FALSE") {
                parsed_response.online = false;
            }
        } else if (name == "PAGES") {
            parsed_response.page = common::parse_uint32(value);
        }
    }

    [[nodiscard]] static auto parse_ustatus(std::string_view response) -> std::optional<Response> {
        // The first line is the type name, the remaining lines are the fields

        const auto lines = common::split(response, common::CRLF);
        if (lines.size() < 2) {
            return std::nullopt;
        }

        // Skip the first line, which contains the type name
        auto fields     = std::span(lines).subspan(1);
        const auto type = parse_ustatus_type(lines.front(), fields);
        if (!type.has_value() || fields.empty()) {
            return std::nullopt;
        }

        Ustatus parsed_response {};

        for (const auto line : fields) {
            parse_ustatus_field(parsed_response, type.value(), common::trim(line));
        }

        return parsed_response;
    }
};

} // namespace brother_laser::pjl
