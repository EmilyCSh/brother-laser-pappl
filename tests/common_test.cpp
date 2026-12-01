// SPDX-License-Identifier: GPL-3.0-only
/*
 *  tests/common_test.cpp
 *
 *  Copyright (C) Emily <info@emy.sh>
 */

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>

import brother_laser.common;

namespace {

using ::testing::ElementsAre;
using ::testing::Optional;
using ::testing::Pair;

TEST(CommonTrim, RemovesLeadingAndTrailingSpacesAndTabs) {
    EXPECT_EQ(brother_laser::common::trim(" \t a b \t "), "a b");
}

TEST(CommonTrim, KeepsStringWithoutPadding) {
    EXPECT_EQ(brother_laser::common::trim("abc"), "abc");
}

TEST(CommonTrim, ReturnsEmptyForBlankInput) {
    EXPECT_EQ(brother_laser::common::trim(""), "");
    EXPECT_EQ(brother_laser::common::trim(" \t "), "");
}

TEST(CommonSplit, SplitsOnDelimiter) {
    EXPECT_THAT(brother_laser::common::split("a\r\nb\r\nc", brother_laser::common::CRLF), ElementsAre("a", "b", "c"));
}

TEST(CommonSplit, KeepsEmptyParts) {
    EXPECT_THAT(brother_laser::common::split("a\r\n\r\nb", brother_laser::common::CRLF), ElementsAre("a", "", "b"));
}

TEST(CommonSplit, ReturnsWholeTextWithoutDelimiter) {
    EXPECT_THAT(brother_laser::common::split("abc", brother_laser::common::CRLF), ElementsAre("abc"));
}

TEST(CommonSplitOnce, SplitsOnFirstDelimiterOnly) {
    EXPECT_THAT(brother_laser::common::split_once("a=b=c", "="), Optional(Pair("a", "b=c")));
}

TEST(CommonSplitOnce, AllowsEmptyFirstPart) {
    EXPECT_THAT(brother_laser::common::split_once("=x", "="), Optional(Pair("", "x")));
}

TEST(CommonSplitOnce, ReturnsNulloptWithoutDelimiter) {
    EXPECT_EQ(brother_laser::common::split_once("abc", "="), std::nullopt);
}

TEST(CommonParseUint32, ParsesValidNumbers) {
    EXPECT_THAT(brother_laser::common::parse_uint32("0"), Optional(0U));
    EXPECT_THAT(brother_laser::common::parse_uint32("10001"), Optional(10001U));
    EXPECT_THAT(brother_laser::common::parse_uint32("4294967295"), Optional(std::numeric_limits<std::uint32_t>::max()));
}

TEST(CommonParseUint32, RejectsOutOfRangeNumbers) {
    EXPECT_EQ(brother_laser::common::parse_uint32("4294967296"), std::nullopt);
    EXPECT_EQ(brother_laser::common::parse_uint32("12345678901"), std::nullopt);
}

TEST(CommonParseUint32, RejectsInvalidInput) {
    EXPECT_EQ(brother_laser::common::parse_uint32(""), std::nullopt);
    EXPECT_EQ(brother_laser::common::parse_uint32("12a"), std::nullopt);
    EXPECT_EQ(brother_laser::common::parse_uint32("-1"), std::nullopt);
    EXPECT_EQ(brother_laser::common::parse_uint32(" 1"), std::nullopt);
}

TEST(CommonBytesToString, ConvertsBytes) {
    constexpr std::array bytes {std::byte {'a'}, std::byte {'b'}, std::byte {'c'}};
    EXPECT_EQ(brother_laser::common::bytes_to_string(bytes.begin(), bytes.end()), "abc");
}

TEST(CommonBytesToString, ReturnsEmptyForEmptyRange) {
    constexpr std::array<std::byte, 0> bytes {};
    EXPECT_EQ(brother_laser::common::bytes_to_string(bytes.begin(), bytes.end()), "");
}

} // namespace
