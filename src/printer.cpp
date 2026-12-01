// SPDX-License-Identifier: GPL-3.0-only
/*
 *  src/printer.cpp
 *
 *  Copyright (C) Emily <info@emy.sh>
 */

module;
#include <string>
#include <cstddef>
#include <future>
#include <string_view>
#include <memory>
#include <utility>
#include <expected>
#include <functional>
#include <stop_token>
#include <array>
#include <span>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <cstdint>
#include <algorithm>
#include <iterator>
#include <initializer_list>
#include <variant>
#include <vector>
export module brother_laser.printer;
import brother_laser.common;
import brother_laser.pappl;
import brother_laser.pjl;
import brother_laser.printer_worker;

export namespace brother_laser {

class Printer {
private:
    struct PrivateConstructor {
        explicit PrivateConstructor() = default;
    };

    std::string m_driver_name;
    std::string m_device_uri;
    std::shared_ptr<PapplDevice> m_device;
    PrinterWorker m_worker;
    pjl::Parser m_pjl_parser;
    std::deque<pjl::Response> m_response_queue;
    std::mutex m_response_mutex;
    std::condition_variable m_response_condition;
    std::atomic<std::uint32_t> m_next_job_id {0};

public:
    Printer(
        PrivateConstructor /* private constructor */,
        std::string driver_name,
        std::string device_uri,
        std::shared_ptr<PapplDevice> device)
        : m_driver_name(std::move(driver_name)), m_device_uri(std::move(device_uri)), m_device(std::move(device)),
          m_worker(std::bind_front(&Printer::on_listen_callback, this)) {
    }

    ~Printer() {
        try {
            static_cast<void>(reset());
        } catch (...) {
            return;
        }
    }

    Printer(const Printer&)                    = delete;
    auto operator=(const Printer&) -> Printer& = delete;
    Printer(Printer&&)                         = delete;
    auto operator=(Printer&&) -> Printer&      = delete;

    [[nodiscard]] static auto create_shared(const std::string& driver_name, const std::string& device_uri)
        -> std::expected<std::shared_ptr<Printer>, common::DeviceError> {
        auto device = PapplDevice::create_shared(driver_name, device_uri);

        if (!device) {
            return std::unexpected(device.error());
        }

        auto printer = std::make_shared<Printer>(PrivateConstructor {}, driver_name, device_uri, device.value());

        auto result = printer->init();
        if (!result) {
            return std::unexpected(result.error());
        }

        return printer;
    }

    [[nodiscard]] auto send(std::string_view command) -> std::expected<void, common::DeviceError> {
        auto command_copy = std::string(command);

        return m_worker
            .submit({
                [device = m_device, command = std::move(command_copy)] -> std::expected<void, common::DeviceError> {
                    return device->write_all(command);
                },
            })
            .get();
    }

    [[nodiscard]] auto send_with_response(std::initializer_list<std::string_view> commands)
        -> std::future<std::expected<std::vector<pjl::Response>, common::DeviceError>> {
        auto job_name          = "\"" + std::to_string(m_next_job_id++) + "\"";
        const auto job_command = "JOB NAME = " + job_name;
        const auto eoj_command = "EOJ NAME = " + job_name;

        std::vector<std::string_view> all_commands;
        all_commands.reserve(commands.size() + 2);
        all_commands.emplace_back(job_command);
        all_commands.insert(all_commands.end(), commands.begin(), commands.end());
        all_commands.emplace_back(eoj_command);

        const auto sent = send(pjl::build_command(all_commands));
        if (!sent) {
            std::promise<std::expected<std::vector<pjl::Response>, common::DeviceError>> promise;
            promise.set_value(std::unexpected(sent.error()));
            return promise.get_future();
        }

        return std::async(
            std::launch::async,
            [this, job_name = std::move(job_name)] -> std::expected<std::vector<pjl::Response>, common::DeviceError> {
                return wait_job_responses(job_name);
            });
    }

    [[nodiscard]] auto testprint() -> std::expected<void, common::DeviceError> {
        return send(pjl::build_command({"EXECUTE TESTPRINT"}));
    }

private:
    [[nodiscard]] auto reset() -> std::expected<void, common::DeviceError> {
        /* Ensure printer is really reset */
        return send(pjl::build_command({"RESET", "USTATUSOFF"}));
    }

    [[nodiscard]] auto init() -> std::expected<void, common::DeviceError> {
        auto result = reset();
        if (!result) {
            return std::unexpected(result.error());
        }

        return send(pjl::build_command({"USTATUS DEVICE=VERBOSE", "USTATUS JOB=ON", "USTATUS PAGE=ON"}));
    }

    [[nodiscard]] auto wait_job_responses(const std::string& job_name) -> std::vector<pjl::Response> {
        const auto is_target_job_ustatus = [&job_name](pjl::Ustatus::Type type, const pjl::Response& response) -> bool {
            if (!std::holds_alternative<pjl::Ustatus>(response)) {
                return false;
            }

            const auto& status = std::get<pjl::Ustatus>(response);
            return status.type == type && status.message == job_name;
        };

        std::unique_lock lock(m_response_mutex);
        auto job_start = m_response_queue.end();
        auto job_end   = m_response_queue.end();

        m_response_condition.wait(lock, [&] -> bool {
            // Find the start of the target job by looking for a JobStart USTATUS with the matching job name
            job_start = std::ranges::find_if(
                m_response_queue,
                std::bind_front(is_target_job_ustatus, pjl::Ustatus::Type::JobStart));

            // If we haven't found the start of the job, we can't find the end either
            if (job_start == m_response_queue.end()) {
                return false;
            }

            // Find the end of the target job by looking for a JobEnd USTATUS with the matching job name
            job_end = std::ranges::find_if(
                std::ranges::next(job_start),
                m_response_queue.end(),
                std::bind_front(is_target_job_ustatus, pjl::Ustatus::Type::JobEnd));

            // If we haven't found the end of the job, keep waiting
            return job_end != m_response_queue.end();
        });

        // Extract the responses for the target job, excluding both the JobStart and JobEnd responses
        std::vector<pjl::Response> responses(
            std::make_move_iterator(std::ranges::next(job_start)),
            std::make_move_iterator(job_end));

        // Remove the extracted responses from the response queue, including the JobStart and JobEnd responses
        m_response_queue.erase(job_start, std::ranges::next(job_end));

        return responses;
    }

    auto on_listen_callback(const std::stop_token& stop_token) -> void {
        static_cast<void>(stop_token);

        constexpr auto max_bytes = 1024;
        std::array<std::byte, max_bytes> buffer {};

        auto read_bytes = m_device->read(std::span(buffer));

        if (!read_bytes) {
            return;
        }

        for (auto& response : m_pjl_parser.feed(read_bytes.value())) {
            const std::scoped_lock lock(m_response_mutex);
            m_response_queue.emplace_back(std::move(response));
        }

        m_response_condition.notify_all();
    }
};

} // namespace brother_laser
