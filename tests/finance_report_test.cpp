#include <gtest/gtest.h>

#include <filesystem>
#include <optional>

#include "complaint/complaint.h"
#include "customer_orders/customer_orders.h"
#include "finance_report/finance_report.h"
#include "payment/payment.h"
#include "schedule/schedule.h"

namespace {

bool loadEmptyStore(customer_orders::OrderStore& store, std::string& error) {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "foodpanda_finance_report_test.txt";
    std::filesystem::remove(path);
    return store.load(path, error);
}

customer_orders::OrderRecord draftOrder(const std::string& at, int storeId,
                                        int subtotal, int discount,
                                        int itemId, const std::string& itemName,
                                        int unitPrice, int quantity) {
    customer_orders::OrderRecord order;
    order.id = 1;
    order.studentId = "B12902001";
    order.orderedAt = at;
    order.paymentMethod = payment::PaymentMethod::Cash;
    order.itemSubtotal = subtotal;
    order.itemDiscount = discount;
    order.deliveryFee = 0;
    order.deliveryDiscount = 0;
    order.tip = 0;
    order.totalPaid = subtotal - discount;

    customer_orders::StoreOrder store;
    store.id = 10;
    store.storeId = storeId;
    store.storeName = "測試店";
    store.itemSubtotal = subtotal;
    store.itemDiscount = discount;
    store.totalPaid = subtotal - discount;
    store.items.push_back({itemId, itemName, unitPrice, quantity});
    order.stores.push_back(store);
    return order;
}

TEST(FinanceReportTest, AggregatesMonthsAndKeepsZeroPeriods) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(loadEmptyStore(store, error)) << error;
    ASSERT_TRUE(store.add(draftOrder("2026-12-10 12:00", 1, 200, 20,
                                     101, "便當", 100, 2), error).has_value());
    ASSERT_TRUE(store.add(draftOrder("2026-11-10 12:00", 1, 100, 0,
                                     102, "飲料", 50, 2), error).has_value());

    const std::vector<finance_report::PeriodRow> rows =
        finance_report::aggregate(store, 1, finance_report::PeriodType::Month,
                                  {2026, 10, 2026, 12});
    ASSERT_EQ(rows.size(), 3U);
    EXPECT_EQ(rows[0].netSales, 0);
    EXPECT_EQ(rows[0].orderCount, 0);
    EXPECT_EQ(rows[1].netSales, 100);
    EXPECT_EQ(rows[1].orderCount, 1);
    EXPECT_EQ(rows[2].netSales, 180);
    EXPECT_EQ(rows[2].orderCount, 1);
}

TEST(FinanceReportTest, IsolatesStoresAndCountsPaidDeliveringAndCompleted) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(loadEmptyStore(store, error)) << error;

    customer_orders::OrderRecord paid = draftOrder("2026-12-10 12:00", 1, 300, 30,
                                                   101, "便當", 300, 1);
    const std::optional<int> paidId = store.add(paid, error);
    ASSERT_TRUE(paidId.has_value()) << error;

    customer_orders::OrderRecord completed = draftOrder("2026-12-11 12:00", 1, 500, 100,
                                                         102, "套餐", 500, 1);
    const std::optional<int> completedId = store.add(completed, error);
    ASSERT_TRUE(completedId.has_value()) << error;
    ASSERT_TRUE(store.markDelivering(store.find(*completedId)->stores.front().id, 1, error)) << error;
    ASSERT_TRUE(store.markCompleted(store.find(*completedId)->stores.front().id, "B12902001", error)) << error;

    customer_orders::OrderRecord delivering = draftOrder("2026-12-12 12:00", 1, 400, 50,
                                                         103, "外送餐", 400, 1);
    const std::optional<int> deliveringId = store.add(delivering, error);
    ASSERT_TRUE(deliveringId.has_value()) << error;
    ASSERT_TRUE(store.markDelivering(store.find(*deliveringId)->stores.front().id, 1, error)) << error;

    customer_orders::OrderRecord other = draftOrder("2026-12-12 12:00", 2, 900, 0,
                                                     104, "其他店", 900, 1);
    ASSERT_TRUE(store.add(other, error).has_value());

    const std::vector<finance_report::PeriodRow> rows =
        finance_report::aggregate(store, 1, finance_report::PeriodType::Month,
                                  {2026, 12, 2026, 12});
    ASSERT_EQ(rows.size(), 1U);
    EXPECT_EQ(rows[0].netSales, 1020);
    EXPECT_EQ(rows[0].orderCount, 3);
}

TEST(FinanceReportTest, SupportsQuarterYearAndTodayRevenue) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(loadEmptyStore(store, error)) << error;
    ASSERT_TRUE(store.add(draftOrder("2026-01-10 12:00", 1, 100, 0,
                                     101, "便當", 100, 1), error).has_value());
    customer_orders::OrderRecord delivering = draftOrder("2026-10-10 12:00", 1, 200, 20,
                                                         102, "套餐", 200, 1);
    const std::optional<int> deliveringId = store.add(delivering, error);
    ASSERT_TRUE(deliveringId.has_value()) << error;
    ASSERT_TRUE(store.markDelivering(store.find(*deliveringId)->stores.front().id, 1, error)) << error;

    const std::vector<finance_report::PeriodRow> quarters =
        finance_report::aggregate(store, 1, finance_report::PeriodType::Quarter,
                                  {2026, 1, 2026, 4});
    ASSERT_EQ(quarters.size(), 4U);
    EXPECT_EQ(quarters[0].netSales, 100);
    EXPECT_EQ(quarters[3].netSales, 180);

    const std::vector<finance_report::PeriodRow> years =
        finance_report::aggregate(store, 1, finance_report::PeriodType::Year,
                                  {2025, 1, 2026, 1});
    ASSERT_EQ(years.size(), 2U);
    EXPECT_EQ(years[0].netSales, 0);
    EXPECT_EQ(years[1].netSales, 280);

    const schedule::Minutes now = *schedule::parseTime("2026-10-10 18:00");
    EXPECT_EQ(finance_report::todayRevenue(store, 1, now), 180);
}

TEST(FinanceReportTest, RejectsInvalidRangeAndRanksTopItems) {
    EXPECT_FALSE(finance_report::validRange(finance_report::PeriodType::Month,
                                            {2026, 12, 2026, 11}));
    EXPECT_FALSE(finance_report::validRange(finance_report::PeriodType::Quarter,
                                            {2026, 4, 2025, 4}));

    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(loadEmptyStore(store, error)) << error;
    ASSERT_TRUE(store.add(draftOrder("2026-12-10 12:00", 1, 300, 0,
                                     101, "便當", 100, 3), error).has_value());
    ASSERT_TRUE(store.add(draftOrder("2026-12-11 12:00", 1, 200, 0,
                                     102, "飲料", 100, 2), error).has_value());

    const std::vector<finance_report::HotItem> items =
        finance_report::hotItems(store, 1, finance_report::PeriodType::Month,
                                 {2026, 12, 2026, 12});
    ASSERT_EQ(items.size(), 2U);
    EXPECT_EQ(items[0].name, "便當");
    EXPECT_EQ(items[0].quantity, 3);
}

}  // namespace

TEST(FinanceReportTest, DeductsAcceptedComplaintRefunds) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(loadEmptyStore(store, error)) << error;
    const std::filesystem::path complaintPath =
        std::filesystem::temp_directory_path() / "foodpanda_finance_report_complaints.txt";
    std::filesystem::remove(complaintPath);
    complaint::complaints().load(complaintPath);

    // 四筆 12/10 的訂單，淨額各 180：同意退 50、同意退 999（最多扣到 0）、駁回、待處理
    std::vector<int> storeOrderIds;
    for (int i = 0; i < 4; ++i) {
        const auto id = store.add(draftOrder("2026-12-10 12:00", 1, 200, 20, 101, "便當", 100, 2), error);
        ASSERT_TRUE(id.has_value()) << error;
        storeOrderIds.push_back(store.find(*id)->stores.front().id);
    }
    const auto fileComplaint = [&](int storeOrderId, int refund) {
        complaint::Complaint c;
        c.studentId = "B12902001";
        c.orderId = storeOrderId;
        c.storeId = 1;
        c.time = *schedule::parseTime("2026-12-11 12:00");
        c.description = "少送";
        c.refund = refund;
        return complaint::complaints().add(c);
    };
    ASSERT_TRUE(complaint::complaints().resolve(fileComplaint(storeOrderIds[0], 50),
                                                complaint::Status::Accepted, "已退款"));
    ASSERT_TRUE(complaint::complaints().resolve(fileComplaint(storeOrderIds[1], 999),
                                                complaint::Status::Accepted, "全退"));
    ASSERT_TRUE(complaint::complaints().resolve(fileComplaint(storeOrderIds[2], 30),
                                                complaint::Status::Rejected, "不退"));
    ASSERT_GT(fileComplaint(storeOrderIds[3], 40), 0);

    const auto rows = finance_report::aggregate(store, 1, finance_report::PeriodType::Month, {2026, 12, 2026, 12});
    ASSERT_EQ(rows.size(), 1U);
    EXPECT_EQ(rows[0].refunds, 50 + 180);
    EXPECT_EQ(rows[0].netSales, 180 * 4 - 50 - 180);
    EXPECT_EQ(rows[0].orderCount, 4);
    EXPECT_EQ(finance_report::todayRevenue(store, 1, *schedule::parseTime("2026-12-10 18:00")), 180 * 4 - 50 - 180);
    // 顧客記帳扣掉同樣的退款（999 一樣只算到餐點淨額 180）
    customer_orders::SpendingSummary spending;
    ASSERT_TRUE(store.spendingSummary("B12902001", *schedule::parseTime("2026-12-10 18:00"), spending, error)) << error;
    EXPECT_EQ(spending.today, 180 * 4 - 50 - 180);
    // 熱門餐點不扣退款
    const auto items = finance_report::hotItems(store, 1, finance_report::PeriodType::Month, {2026, 12, 2026, 12});
    ASSERT_FALSE(items.empty());
    EXPECT_EQ(items.front().grossSales, 200 * 4);

    complaint::complaints() = complaint::ComplaintStore{};  // 不影響其他測試
    std::filesystem::remove(complaintPath);
}
