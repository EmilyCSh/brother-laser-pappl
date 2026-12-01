// SPDX-License-Identifier: GPL-3.0-only
/*
 *  tests/printer_worker_test.cpp
 *
 *  Copyright (C) Emily <info@emy.sh>
 */

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <chrono>
#include <expected>
#include <future>
#include <stop_token>

import brother_laser.common;
import brother_laser.printer_worker;

namespace {

using ::testing::_;
using ::testing::AtLeast;
using ::testing::InSequence;
using ::testing::MockFunction;
using ::testing::NiceMock;
using ::testing::Return;

using JobResult    = std::expected<void, brother_laser::common::DeviceError>;
using ListenerMock = MockFunction<void(const std::stop_token&)>;
using JobMock      = MockFunction<JobResult()>;

constexpr auto TEST_TIMEOUT = std::chrono::seconds(5);

TEST(PrinterWorker, StartsInWorkingState) {
    NiceMock<ListenerMock> listener;
    brother_laser::PrinterWorker worker(listener.AsStdFunction());

    EXPECT_EQ(worker.get_energy_state(), brother_laser::PrinterWorker::EnergyState::WORKING);
}

TEST(PrinterWorker, EmptySubmitCompletesImmediately) {
    NiceMock<ListenerMock> listener;
    brother_laser::PrinterWorker worker(listener.AsStdFunction());

    auto result = worker.submit({});

    ASSERT_EQ(result.wait_for(std::chrono::seconds(0)), std::future_status::ready);
    EXPECT_TRUE(result.get().has_value());
}

TEST(PrinterWorker, RunsJobsInOrder) {
    NiceMock<ListenerMock> listener;
    JobMock first;
    JobMock second;
    JobMock third;

    {
        const InSequence sequence;
        EXPECT_CALL(first, Call()).WillOnce(Return(JobResult {}));
        EXPECT_CALL(second, Call()).WillOnce(Return(JobResult {}));
        EXPECT_CALL(third, Call()).WillOnce(Return(JobResult {}));
    }

    brother_laser::PrinterWorker worker(listener.AsStdFunction());
    auto result = worker.submit({first.AsStdFunction(), second.AsStdFunction(), third.AsStdFunction()});

    ASSERT_EQ(result.wait_for(TEST_TIMEOUT), std::future_status::ready);
    EXPECT_TRUE(result.get().has_value());
}

TEST(PrinterWorker, StopsAtFirstFailingJob) {
    NiceMock<ListenerMock> listener;
    JobMock first;
    JobMock failing;
    JobMock skipped;

    {
        const InSequence sequence;
        EXPECT_CALL(first, Call()).WillOnce(Return(JobResult {}));
        EXPECT_CALL(failing, Call())
            .WillOnce(Return(JobResult {std::unexpect, brother_laser::common::DeviceError::WriteFailed}));
    }

    EXPECT_CALL(skipped, Call()).Times(0);

    brother_laser::PrinterWorker worker(listener.AsStdFunction());
    auto result = worker.submit({first.AsStdFunction(), failing.AsStdFunction(), skipped.AsStdFunction()});

    ASSERT_EQ(result.wait_for(TEST_TIMEOUT), std::future_status::ready);
    const auto value = result.get();
    ASSERT_FALSE(value.has_value());
    EXPECT_EQ(value.error(), brother_laser::common::DeviceError::WriteFailed);
}

TEST(PrinterWorker, RunsSeparateSubmissionsIndependently) {
    NiceMock<ListenerMock> listener;
    JobMock failing;
    JobMock succeeding;

    EXPECT_CALL(failing, Call())
        .WillOnce(Return(JobResult {std::unexpect, brother_laser::common::DeviceError::ReadFailed}));
    EXPECT_CALL(succeeding, Call()).WillOnce(Return(JobResult {}));

    brother_laser::PrinterWorker worker(listener.AsStdFunction());
    auto failed    = worker.submit({failing.AsStdFunction()});
    auto succeeded = worker.submit({succeeding.AsStdFunction()});

    ASSERT_EQ(failed.wait_for(TEST_TIMEOUT), std::future_status::ready);
    ASSERT_EQ(succeeded.wait_for(TEST_TIMEOUT), std::future_status::ready);
    EXPECT_FALSE(failed.get().has_value());
    EXPECT_TRUE(succeeded.get().has_value());
}

TEST(PrinterWorker, CallsListenerBeforeRunningJobs) {
    ListenerMock listener;
    JobMock job;

    EXPECT_CALL(listener, Call(_)).Times(AtLeast(1));
    EXPECT_CALL(job, Call()).WillOnce(Return(JobResult {}));

    brother_laser::PrinterWorker worker(listener.AsStdFunction());
    auto result = worker.submit({job.AsStdFunction()});

    ASSERT_EQ(result.wait_for(TEST_TIMEOUT), std::future_status::ready);
    worker.stop();
}

TEST(PrinterWorker, StopIsIdempotent) {
    NiceMock<ListenerMock> listener;
    brother_laser::PrinterWorker worker(listener.AsStdFunction());

    worker.stop();
    worker.stop();
}

} // namespace
