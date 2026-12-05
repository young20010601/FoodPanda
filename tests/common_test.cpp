#include "common/input.h"

#include <sstream>

#include <gtest/gtest.h>

TEST(ReadLineTest, ReadsEachLine) {
    std::istringstream in("第一行\n  有空白  \n\nlast");
    EXPECT_EQ(common::readLine(in), "第一行");
    EXPECT_EQ(common::readLine(in), "  有空白  ");  // 只去掉 \r，不動前後空白
    EXPECT_EQ(common::readLine(in), "");           // 空行回傳空字串，不是 nullopt
    EXPECT_EQ(common::readLine(in), "last");       // 最後一行沒有換行也讀得到
    EXPECT_EQ(common::readLine(in), std::nullopt);  // 讀完回傳 nullopt
}

TEST(ReadLineTest, StripsTrailingCarriageReturn) {
    std::istringstream in("abc\r\n\r\n");
    EXPECT_EQ(common::readLine(in), "abc");
    EXPECT_EQ(common::readLine(in), "");
    EXPECT_EQ(common::readLine(in), std::nullopt);
}

TEST(ReadLineTest, EmptyInputReturnsNullopt) {
    std::istringstream in("");
    EXPECT_EQ(common::readLine(in), std::nullopt);
}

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
