#include "common/input.h"

#include <gtest/gtest.h>

TEST(ParseIntTest, AcceptsIntegers) {
    EXPECT_EQ(common::parseInt("42"), 42);
    EXPECT_EQ(common::parseInt("-7"), -7);
    EXPECT_EQ(common::parseInt("  3  "), 3);
    EXPECT_EQ(common::parseInt("5\r"), 5);  // Windows 換行留下的 \r
}

TEST(ParseIntTest, RejectsInvalidInput) {
    EXPECT_EQ(common::parseInt(""), std::nullopt);
    EXPECT_EQ(common::parseInt("   "), std::nullopt);
    EXPECT_EQ(common::parseInt("abc"), std::nullopt);
    EXPECT_EQ(common::parseInt("12abc"), std::nullopt);
    EXPECT_EQ(common::parseInt("1 2"), std::nullopt);
    EXPECT_EQ(common::parseInt("99999999999"), std::nullopt);  // 超出 int 範圍
}
