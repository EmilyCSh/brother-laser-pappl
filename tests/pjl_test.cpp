// SPDX-License-Identifier: GPL-3.0-only
/*
 *  tests/pjl_test.cpp
 *
 *  Copyright (C) Emily <info@emy.sh>
 */

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

import brother_laser.pjl;

namespace {

using ::testing::AllOf;
using ::testing::ElementsAre;
using ::testing::Eq;
using ::testing::Field;
using ::testing::IsEmpty;
using ::testing::Optional;
using ::testing::VariantWith;

auto feed(brother_laser::pjl::Parser& parser, std::string_view data) -> std::vector<brother_laser::pjl::Response> {
    return parser.feed(std::as_bytes(std::span(data)));
}

auto echo(const std::string& value) {
    return VariantWith<brother_laser::pjl::ResponseEcho>(Field(&brother_laser::pjl::ResponseEcho::value, value));
}

// build_command

TEST(PjlBuildCommand, WrapsSingleCommandInUel) {
    EXPECT_EQ(
        brother_laser::pjl::build_command("ECHO Hello"),
        std::string(brother_laser::pjl::UEL) + "@PJL ECHO Hello\r\n" + std::string(brother_laser::pjl::UEL));
}

TEST(PjlBuildCommand, WrapsMultipleCommandsInSingleUelPair) {
    EXPECT_EQ(
        brother_laser::pjl::build_command({"RESET", "USTATUSOFF"}),
        std::string(brother_laser::pjl::UEL) + "@PJL RESET\r\n@PJL USTATUSOFF\r\n"
            + std::string(brother_laser::pjl::UEL));
}

TEST(PjlBuildCommand, EmptyCommandListProducesOnlyUel) {
    EXPECT_EQ(
        brother_laser::pjl::build_command(std::span<const std::string_view> {}),
        std::string(brother_laser::pjl::UEL) + std::string(brother_laser::pjl::UEL));
}

// Parser: ECHO

TEST(PjlParser, ParsesEcho) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL ECHO Hello\r\n\f"), ElementsAre(echo("Hello")));
}

TEST(PjlParser, TrimsEchoValue) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL ECHO   Hello  \r\n\f"), ElementsAre(echo("Hello")));
}

// Parser: INQUIRE / DINQUIRE

TEST(PjlParser, ParsesInquire) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(
        feed(parser, "@PJL INQUIRE COPIES\r\n1\r\n\f"),
        ElementsAre(
            VariantWith<brother_laser::pjl::ResponseVariable>(AllOf(
                Field(
                    &brother_laser::pjl::ResponseVariable::type,
                    brother_laser::pjl::ResponseVariable::Type::UserInquire),
                Field(&brother_laser::pjl::ResponseVariable::name, "COPIES"),
                Field(&brother_laser::pjl::ResponseVariable::value, Optional(std::string("1")))))));
}

TEST(PjlParser, ParsesDinquireWithUnknownValue) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(
        feed(parser, "@PJL DINQUIRE ORIENTATION\r\n\"?\"\r\n\f"),
        ElementsAre(
            VariantWith<brother_laser::pjl::ResponseVariable>(AllOf(
                Field(
                    &brother_laser::pjl::ResponseVariable::type,
                    brother_laser::pjl::ResponseVariable::Type::DefaultInquire),
                Field(&brother_laser::pjl::ResponseVariable::name, "ORIENTATION"),
                Field(&brother_laser::pjl::ResponseVariable::value, Eq(std::nullopt))))));
}

TEST(PjlParser, RejectsVariableWithExtraLines) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL INQUIRE COPIES\r\n1\r\n2\r\n\f"), IsEmpty());
}

TEST(PjlParser, RejectsVariableWithoutValue) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL INQUIRE COPIES\r\n\f"), IsEmpty());
}

// Parser: INFO

TEST(PjlParser, ParsesInfoValues) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(
        feed(parser, "@PJL INFO STATUS\r\nCODE=10001\r\nDISPLAY=\"READY\"\r\nONLINE=TRUE\r\n\f"),
        ElementsAre(
            VariantWith<brother_laser::pjl::ResponseInfo>(AllOf(
                Field(&brother_laser::pjl::ResponseInfo::name, "STATUS"),
                Field(
                    &brother_laser::pjl::ResponseInfo::values,
                    Optional(ElementsAre("CODE=10001", "DISPLAY=\"READY\"", "ONLINE=TRUE")))))));
}

TEST(PjlParser, ParsesInfoWithUnknownCategory) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(
        feed(parser, "@PJL INFO FOO\r\n?\r\n\f"),
        ElementsAre(
            VariantWith<brother_laser::pjl::ResponseInfo>(AllOf(
                Field(&brother_laser::pjl::ResponseInfo::name, "FOO"),
                Field(&brother_laser::pjl::ResponseInfo::values, Eq(std::nullopt))))));
}

TEST(PjlParser, RejectsInfoWithoutValues) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL INFO STATUS\r\n\f"), IsEmpty());
}

// Parser: USTATUS

TEST(PjlParser, ParsesUstatusDevice) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(
        feed(parser, "@PJL USTATUS DEVICE\r\nCODE=10001\r\nDISPLAY=\"READY\"\r\nONLINE=TRUE\r\n\f"),
        ElementsAre(
            VariantWith<brother_laser::pjl::Ustatus>(AllOf(
                Field(&brother_laser::pjl::Ustatus::type, brother_laser::pjl::Ustatus::Type::Device),
                Field(&brother_laser::pjl::Ustatus::code, Optional(10001U)),
                Field(&brother_laser::pjl::Ustatus::message, Optional(std::string("\"READY\""))),
                Field(&brother_laser::pjl::Ustatus::online, Optional(true)),
                Field(&brother_laser::pjl::Ustatus::page, Eq(std::nullopt))))));
}

TEST(PjlParser, ParsesUstatusDeviceOffline) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(
        feed(parser, "@PJL USTATUS DEVICE\r\nCODE=40000\r\nONLINE=FALSE\r\n\f"),
        ElementsAre(
            VariantWith<brother_laser::pjl::Ustatus>(AllOf(
                Field(&brother_laser::pjl::Ustatus::code, Optional(40000U)),
                Field(&brother_laser::pjl::Ustatus::online, Optional(false))))));
}

TEST(PjlParser, ParsesUstatusJobStart) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(
        feed(parser, "@PJL USTATUS JOB\r\nSTART\r\nNAME=\"0\"\r\n\f"),
        ElementsAre(
            VariantWith<brother_laser::pjl::Ustatus>(AllOf(
                Field(&brother_laser::pjl::Ustatus::type, brother_laser::pjl::Ustatus::Type::JobStart),
                Field(&brother_laser::pjl::Ustatus::message, Optional(std::string("\"0\"")))))));
}

TEST(PjlParser, ParsesUstatusJobEnd) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(
        feed(parser, "@PJL USTATUS JOB\r\nEND\r\nNAME=\"0\"\r\nPAGES=2\r\n\f"),
        ElementsAre(
            VariantWith<brother_laser::pjl::Ustatus>(AllOf(
                Field(&brother_laser::pjl::Ustatus::type, brother_laser::pjl::Ustatus::Type::JobEnd),
                Field(&brother_laser::pjl::Ustatus::message, Optional(std::string("\"0\""))),
                Field(&brother_laser::pjl::Ustatus::page, Optional(2U))))));
}

TEST(PjlParser, ParsesUstatusPage) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(
        feed(parser, "@PJL USTATUS PAGE\r\n3\r\n\f"),
        ElementsAre(
            VariantWith<brother_laser::pjl::Ustatus>(AllOf(
                Field(&brother_laser::pjl::Ustatus::type, brother_laser::pjl::Ustatus::Type::Page),
                Field(&brother_laser::pjl::Ustatus::page, Optional(3U))))));
}

TEST(PjlParser, ParsesUstatusTimed) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(
        feed(parser, "@PJL USTATUS TIMED\r\nCODE=10001\r\n\f"),
        ElementsAre(
            VariantWith<brother_laser::pjl::Ustatus>(AllOf(
                Field(&brother_laser::pjl::Ustatus::type, brother_laser::pjl::Ustatus::Type::Timed),
                Field(&brother_laser::pjl::Ustatus::code, Optional(10001U))))));
}

TEST(PjlParser, RejectsUnknownUstatusType) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL USTATUS FOO\r\nCODE=1\r\n\f"), IsEmpty());
}

TEST(PjlParser, RejectsJobWithUnknownState) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL USTATUS JOB\r\nFOO\r\nNAME=\"0\"\r\n\f"), IsEmpty());
}

TEST(PjlParser, RejectsJobWithoutFields) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL USTATUS JOB\r\nSTART\r\n\f"), IsEmpty());
}

// Parser: message raw

TEST(PjlParser, IgnoresUnknownMessageType) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL FOO BAR\r\n\f"), IsEmpty());
}

TEST(PjlParser, IgnoresMessageWithoutPayload) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL ECHO\r\n\f"), IsEmpty());
}

TEST(PjlParser, DropsMessageWithoutTrailingCrlfAndContinues) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL ECHO A\f@PJL ECHO B\r\n\f"), ElementsAre(echo("B")));
}

TEST(PjlParser, DiscardsGarbageBeforePrefix) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "garbage\r\n@PJL ECHO A\r\n\f"), ElementsAre(echo("A")));
}

TEST(PjlParser, SkipsPrefixNotFollowedBySpace) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJLX@PJL ECHO A\r\n\f"), ElementsAre(echo("A")));
}

TEST(PjlParser, ParsesMultipleMessagesInOrder) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(
        feed(parser, "@PJL ECHO A\r\n\f@PJL ECHO B\r\n\f@PJL ECHO C\r\n\f"),
        ElementsAre(echo("A"), echo("B"), echo("C")));
}

TEST(PjlParser, WaitsForFormFeedAcrossFeeds) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJL ECHO A"), IsEmpty());
    EXPECT_THAT(feed(parser, "\r\n\f"), ElementsAre(echo("A")));
}

TEST(PjlParser, HandlesPrefixSplitAcrossFeeds) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, "@PJ"), IsEmpty());
    EXPECT_THAT(feed(parser, "L"), IsEmpty());
    EXPECT_THAT(feed(parser, " ECHO A\r\n\f"), ElementsAre(echo("A")));
}

TEST(PjlParser, HandlesByteByByteFeed) {
    brother_laser::pjl::Parser parser;
    constexpr std::string_view data = "@PJL USTATUS PAGE\r\n7\r\n\f@PJL ECHO done\r\n\f";

    std::vector<brother_laser::pjl::Response> responses;
    for (std::size_t index = 0; index < data.size(); ++index) {
        for (auto& response : feed(parser, data.substr(index, 1))) {
            responses.emplace_back(std::move(response));
        }
    }

    EXPECT_THAT(
        responses,
        ElementsAre(
            VariantWith<brother_laser::pjl::Ustatus>(AllOf(
                Field(&brother_laser::pjl::Ustatus::type, brother_laser::pjl::Ustatus::Type::Page),
                Field(&brother_laser::pjl::Ustatus::page, Optional(7U)))),
            echo("done")));
}

TEST(PjlParser, EmptyFeedReturnsNothing) {
    brother_laser::pjl::Parser parser;
    EXPECT_THAT(feed(parser, ""), IsEmpty());
}

} // namespace
