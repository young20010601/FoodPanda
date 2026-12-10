#include <gtest/gtest.h>

#include <filesystem>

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

TEST(FinanceReportTest, IsolatesStoresAndCountsPaidAndCompleted) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(loadEmptyStore(store, error)) << error;

    customer_orders::OrderRecord paid = draftOrder("2026-12-10 12:00", 1, 300, 30,
                                                   101, "便當", 300, 1);
    paid.stores.front().status = customer_orders::OrderStatus::Paid;
    ASSERT_TRUE(store.add(paid, error).has_value());

    customer_orders::OrderRecord completed = draftOrder("2026-12-11 12:00", 1, 500, 100,
                                                         102, "套餐", 500, 1);
    completed.stores.front().status = customer_orders::OrderStatus::Completed;
    ASSERT_TRUE(store.add(completed, error).has_value());

    customer_orders::OrderRecord other = draftOrder("2026-12-12 12:00", 2, 900, 0,
                                                     103, "其他店", 900, 1);
    ASSERT_TRUE(store.add(other, error).has_value());

    const std::vector<finance_report::PeriodRow> rows =
        finance_report::aggregate(store, 1, finance_report::PeriodType::Month,
                                  {2026, 12, 2026, 12});
    ASSERT_EQ(rows.size(), 1U);
    EXPECT_EQ(rows[0].netSales, 670);
    EXPECT_EQ(rows[0].orderCount, 2);
}

TEST(FinanceReportTest, SupportsQuarterYearAndTodayRevenue) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(loadEmptyStore(store, error)) << error;
    ASSERT_TRUE(store.add(draftOrder("2026-01-10 12:00", 1, 100, 0,
                                     101, "便當", 100, 1), error).has_value());
    ASSERT_TRUE(store.add(draftOrder("2026-10-10 12:00", 1, 200, 20,
                                     102, "套餐", 200, 1), error).has_value());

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
