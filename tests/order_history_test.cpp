#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "order_history/order_history.h"

namespace {

class TemporaryOrderFile {
public:
    TemporaryOrderFile() {
        const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("foodpanda_customer_orders_" + std::to_string(ticks) + ".txt");
    }

    ~TemporaryOrderFile() {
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

}  // namespace

TEST(OrderHistoryTest, MissingCustomerOrderFileReturnsNoRecords) {
    TemporaryOrderFile file;
    std::vector<order_history::OrderRecord> orders = {
        {"sentinel", "", "", "", "", "", order_history::OrderStatus::Pending, 0},
    };
    std::string error;

    EXPECT_TRUE(order_history::loadOrders(file.path(), 10, orders, error)) << error;
    EXPECT_TRUE(orders.empty());
    EXPECT_FALSE(std::filesystem::exists(file.path()));
}

TEST(OrderHistoryTest, LoadsOnlySelectedStoreAndMapsRealStatuses) {
    TemporaryOrderFile file;
    writeFile(file.path(),
              "CUSTOMER_ORDERS|1|20\n"
              "O|1|B12902001|2026-12-11 12:30|CASH|200|20|0|0|10|230|2\n"
              "S|1|2|10|椰林雞腿便當|100|10|10|0|5|115|PAID\n"
              "L|2|101|雞腿便當|100|2\n"
              "S|1|3|20|其他店家|100|10|10|0|5|115|COMPLETED\n"
              "L|3|201|排骨便當|100|1\n"
              "O|2|B12902002|2026-12-10 10:00|CARD|50|10|0|0|0|60|1\n"
              "S|2|4|10|椰林雞腿便當|50|10|10|0|0|60|COMPLETED\n"
              "L|4|102|控肉便當|50|1\n");
    std::vector<order_history::OrderRecord> orders;
    std::string error;

    ASSERT_TRUE(order_history::loadOrders(file.path(), 10, orders, error)) << error;
    ASSERT_EQ(orders.size(), 2u);
    EXPECT_EQ(orders.front().id, "#2");
    EXPECT_EQ(orders.front().studentId, "B12902001");
    EXPECT_FALSE(orders.front().nickname.empty());
    EXPECT_EQ(orders.front().courier, "未指派");
    EXPECT_EQ(orders.front().items, "雞腿便當 ×2");
    EXPECT_EQ(orders.front().orderedAt, "2026-12-11 12:30");
    EXPECT_EQ(orders.front().status, order_history::OrderStatus::Pending);
    EXPECT_EQ(orders.front().totalPrice, 115);
    EXPECT_EQ(orders.back().id, "#4");
    EXPECT_EQ(orders.back().status, order_history::OrderStatus::Completed);
}

TEST(OrderHistoryTest, LoadsAllStoreRecordsForExistingThreeArgumentApi) {
    TemporaryOrderFile file;
    writeFile(file.path(),
              "CUSTOMER_ORDERS|1|12\n"
              "O|1|B12902001|2026-12-11 12:30|CASH|100|10|0|0|0|110|2\n"
              "S|1|2|10|店家一|50|5|5|0|0|55|PAID\n"
              "L|2|101|A餐|50|1\n"
              "S|1|3|20|店家二|50|5|5|0|0|55|COMPLETED\n"
              "L|3|201|B餐|50|1\n");
    std::vector<order_history::OrderRecord> orders;
    std::string error;

    ASSERT_TRUE(order_history::loadOrders(file.path(), orders, error)) << error;
    EXPECT_EQ(orders.size(), 2u);
}

TEST(OrderHistoryTest, RejectsMalformedCustomerOrderRows) {
    TemporaryOrderFile file;
    writeFile(file.path(),
              "CUSTOMER_ORDERS|1|5\n"
              "O|1|INVALID|2026-12-11 12:30|CASH|100|10|0|0|0|110|1\n"
              "S|1|2|10|店家一|100|10|10|0|0|110|PAID\n"
              "L|2|101|A餐|100|1\n");
    std::vector<order_history::OrderRecord> orders = {
        {"sentinel", "", "", "", "", "", order_history::OrderStatus::Pending, 0},
    };
    std::string error;

    EXPECT_FALSE(order_history::loadOrders(file.path(), 10, orders, error));
    EXPECT_TRUE(orders.empty());
    EXPECT_NE(error.find("第 2 行"), std::string::npos);
}
