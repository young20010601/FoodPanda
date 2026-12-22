#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "complaint/complaint.h"
#include "order_history/order_history.h"
#include "order_notes/order_notes.h"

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
              "L|4|102|控肉便當|50|1\n"
              "S|2|5|10|椰林雞腿便當|50|10|10|0|0|60|DELIVERING\n"
              "L|5|103|招牌便當|50|1\n");
    std::vector<order_history::OrderRecord> orders;
    std::string error;

    ASSERT_TRUE(order_history::loadOrders(file.path(), 10, orders, error)) << error;
    ASSERT_EQ(orders.size(), 3u);
    EXPECT_EQ(orders.front().id, "#2");
    EXPECT_EQ(orders.front().studentId, "B12902001");
    EXPECT_FALSE(orders.front().nickname.empty());
    EXPECT_EQ(orders.front().courier, "未指派");
    EXPECT_EQ(orders.front().items, "雞腿便當 ×2");
    EXPECT_EQ(orders.front().orderedAt, "2026-12-11 12:30");
    EXPECT_EQ(orders.front().status, order_history::OrderStatus::Pending);
    EXPECT_EQ(orders.front().totalPrice, 115);
    EXPECT_EQ(orders[1].id, "#5");
    EXPECT_EQ(orders[1].status, order_history::OrderStatus::Delivering);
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

TEST(OrderHistoryTest, ShowsAcceptedComplaintRefundOnly) {
    TemporaryOrderFile file;
    writeFile(file.path(),
              "CUSTOMER_ORDERS|1|20\n"
              "O|1|B12902001|2026-12-11 12:30|CASH|300|30|0|0|0|300|3\n"
              "S|1|2|10|椰林雞腿便當|100|10|10|0|0|110|COMPLETED\n"
              "L|2|101|雞腿便當|100|1\n"
              "S|1|3|10|椰林雞腿便當|100|10|10|0|0|110|COMPLETED\n"
              "L|3|101|雞腿便當|100|1\n"
              "S|1|4|10|椰林雞腿便當|100|10|10|0|0|110|COMPLETED\n"
              "L|4|101|雞腿便當|100|1\n");
    const std::filesystem::path complaintPath =
        std::filesystem::temp_directory_path() / "foodpanda_order_history_complaints.txt";
    std::filesystem::remove(complaintPath);
    complaint::complaints().load(complaintPath);
    const auto fileComplaint = [](int storeOrderId) {
        complaint::Complaint c;
        c.studentId = "B12902001";
        c.orderId = storeOrderId;
        c.storeId = 10;
        c.description = "少送";
        c.refund = 40;
        return complaint::complaints().add(c);
    };
    ASSERT_TRUE(complaint::complaints().resolve(fileComplaint(2), complaint::Status::Accepted, "已退款"));
    ASSERT_TRUE(complaint::complaints().resolve(fileComplaint(3), complaint::Status::Rejected, "不退"));
    ASSERT_GT(fileComplaint(4), 0);  // 待處理

    std::vector<order_history::OrderRecord> orders;
    std::string error;
    ASSERT_TRUE(order_history::loadOrders(file.path(), 10, orders, error)) << error;
    ASSERT_EQ(orders.size(), 3u);
    for (const auto& order : orders) {
        EXPECT_EQ(order.refunded, order.id == "#2" ? 40 : 0) << order.id;
        EXPECT_EQ(order.totalPrice, 110);  // 原金額不變
    }

    complaint::complaints() = complaint::ComplaintStore{};  // 不影響其他測試
    std::filesystem::remove(complaintPath);
}

TEST(OrderHistoryTest, LoadsCustomerNoteByStoreOrderId) {
    TemporaryOrderFile file;
    writeFile(file.path(),
              "CUSTOMER_ORDERS|1|20\n"
              "O|1|B12902001|2026-12-11 12:30|CASH|200|20|0|0|0|220|2\n"
              "S|1|2|10|椰林雞腿便當|100|10|10|0|0|110|PAID\n"
              "L|2|101|雞腿便當|100|1\n"
              "S|1|3|10|椰林雞腿便當|100|10|10|0|0|110|COMPLETED\n"
              "L|3|101|雞腿便當|100|1\n");
    // 備註存到暫存檔，測試結束換回預設位置
    const std::filesystem::path notesPath =
        std::filesystem::temp_directory_path() / "foodpanda_order_history_notes.txt";
    std::filesystem::remove(notesPath);
    order_notes::setDataPath(notesPath);
    struct NotesPathReset {
        std::filesystem::path path;
        ~NotesPathReset() {
            order_notes::setDataPath(order_notes::DEFAULT_PATH);
            std::filesystem::remove(path);
        }
    } notesPathReset{notesPath};
    std::string error;
    ASSERT_TRUE(order_notes::save(3, "放一樓警衛室", error)) << error;

    std::vector<order_history::OrderRecord> orders;
    ASSERT_TRUE(order_history::loadOrders(file.path(), 10, orders, error)) << error;
    ASSERT_EQ(orders.size(), 2u);
    for (const auto& order : orders) {
        EXPECT_EQ(order.note, order.id == "#3" ? "放一樓警衛室" : "") << order.id;
    }
}

TEST(OrderHistoryTest, SkipsAbandonedResaleRows) {
    // 棄單轉賣後 customer_orders.txt 會有 R 列，店家訂單紀錄要照常讀得到
    TemporaryOrderFile file;
    writeFile(file.path(),
              "CUSTOMER_ORDERS|1|3\n"
              "O|1|B12902001|2026-12-22 09:42|CASH|260|15|0|15|0|260|1\n"
              "S|1|2|10|店家一|260|15|0|0|0|260|DELIVERING|2026-12-22 09:43\n"
              "L|2|701|東京醬油拉麵|260|1\n"
              "R|1|B11902099|B12902001|2026-12-22 09:55|208|店家一|東京醬油拉麵\n");
    std::vector<order_history::OrderRecord> orders;
    std::string error;

    ASSERT_TRUE(order_history::loadOrders(file.path(), 10, orders, error)) << error;
    ASSERT_EQ(orders.size(), 1u);
    EXPECT_EQ(orders.front().id, "#2");
    EXPECT_EQ(orders.front().items, "東京醬油拉麵 ×1");
}
