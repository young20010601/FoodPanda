#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "order_history/order_history.h"

namespace {

class TemporaryCsv {
public:
    TemporaryCsv() {
        const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("foodpanda_order_history_" + std::to_string(ticks) + ".csv");
    }

    ~TemporaryCsv() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }

    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

void writeFile(const std::filesystem::path& path, const std::string& contents) {
    std::ofstream output(path, std::ios::binary);
    output << contents;
}

constexpr const char* HEADER =
    "id,student_id,nickname,courier,items,ordered_at,status,total_price\n";

}  // namespace

TEST(OrderHistoryTest, CreatesDefaultRecordsWhenFileIsMissing) {
    TemporaryCsv file;
    std::vector<order_history::OrderRecord> orders;
    std::string error;

    ASSERT_TRUE(order_history::loadOrders(file.path(), orders, error)) << error;
    EXPECT_EQ(orders.size(), 7u);
    EXPECT_TRUE(std::filesystem::exists(file.path()));
    EXPECT_EQ(orders.front().id, "#1024");
    EXPECT_EQ(orders.front().orderedAt, "2026-12-06 15:10");
}

TEST(OrderHistoryTest, SortsRecordsAndParsesQuotedCommas) {
    TemporaryCsv file;
    writeFile(file.path(), std::string(HEADER) +
                              "#1,B12902001,\"林,小明\",陳先生,\"雞腿便當 ×2；紅茶 ×1\",2026-12-05 12:00,已完成,230\n"
                              "#2,B12902002,王小華,李小姐,排骨便當 ×1,2026-12-06 12:00,配送中,100\n");
    std::vector<order_history::OrderRecord> orders;
    std::string error;

    ASSERT_TRUE(order_history::loadOrders(file.path(), orders, error)) << error;
    ASSERT_EQ(orders.size(), 2u);
    EXPECT_EQ(orders.front().id, "#2");
    EXPECT_EQ(orders.back().nickname, "林,小明");
    EXPECT_EQ(orders.back().studentId, "B12902001");
    EXPECT_EQ(orders.back().items, "雞腿便當 ×2；紅茶 ×1");
    EXPECT_EQ(orders.back().status, order_history::OrderStatus::Completed);
}

TEST(OrderHistoryTest, KeepsAnExistingEmptyFileEmpty) {
    TemporaryCsv file;
    writeFile(file.path(), "");
    std::vector<order_history::OrderRecord> orders;
    std::string error;

    ASSERT_TRUE(order_history::loadOrders(file.path(), orders, error)) << error;
    EXPECT_TRUE(orders.empty());
    EXPECT_EQ(std::filesystem::file_size(file.path()), 0u);
}

TEST(OrderHistoryTest, RejectsInvalidRowsWithoutReturningPartialData) {
    TemporaryCsv file;
    const std::string contents = std::string(HEADER) +
                                 "#1,B12902001,林小明,陳先生,雞腿便當 ×1,2026-12-05 12:00,已完成,100\n"
                                 "#2,B12902002,王小華,李小姐,排骨便當 ×1,2026-13-06 12:00,配送中,100\n";
    writeFile(file.path(), contents);
    std::vector<order_history::OrderRecord> orders = {
        {"sentinel", "", "", "", "", "", order_history::OrderStatus::Pending, 0},
    };
    std::string error;

    EXPECT_FALSE(order_history::loadOrders(file.path(), orders, error));
    EXPECT_TRUE(orders.empty());
    EXPECT_NE(error.find("第 3 行"), std::string::npos);
    std::ifstream input(file.path(), std::ios::binary);
    const std::string preserved((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    EXPECT_EQ(preserved, contents);
}

TEST(OrderHistoryTest, RejectsNegativeHourAndMinute) {
    TemporaryCsv file;
    std::vector<order_history::OrderRecord> orders;
    std::string error;

    for (const char* timestamp : {"2026-12-31 -1:00", "2026-12-31 12:-1"}) {
        SCOPED_TRACE(timestamp);
        writeFile(file.path(), std::string(HEADER) +
                                  "#1,B12902001,林小明,陳先生,雞腿便當 ×1," + timestamp + ",已完成,100\n");
        EXPECT_FALSE(order_history::loadOrders(file.path(), orders, error));
        EXPECT_TRUE(orders.empty());
        EXPECT_NE(error.find("第 2 行"), std::string::npos);
    }
}

TEST(OrderHistoryTest, AcceptsHourAndMinuteBounds) {
    TemporaryCsv file;
    writeFile(file.path(), std::string(HEADER) +
                              "#1,B12902001,林小明,陳先生,雞腿便當 ×1,2026-12-31 00:00,已完成,100\n"
                              "#2,B12902002,王小華,李小姐,排骨便當 ×1,2026-12-31 23:59,已完成,100\n");
    std::vector<order_history::OrderRecord> orders;
    std::string error;

    ASSERT_TRUE(order_history::loadOrders(file.path(), orders, error)) << error;
    ASSERT_EQ(orders.size(), 2u);
    EXPECT_EQ(orders.front().orderedAt, "2026-12-31 23:59");
    EXPECT_EQ(orders.back().orderedAt, "2026-12-31 00:00");
}
