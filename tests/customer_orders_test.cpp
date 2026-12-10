#include <filesystem>
#include <fstream>
#include <string>
#include <utility>

#include <gtest/gtest.h>

#include "account/account.h"
#include "customer_orders/customer_orders.h"
#include "menu/menu.h"
#include "payment/payment.h"
#include "schedule/schedule.h"
#include "ui/widgets.h"

namespace {

schedule::Minutes at(const std::string& text) {
    const auto time = schedule::parseTime(text);
    EXPECT_TRUE(time.has_value()) << text;
    return time.value_or(schedule::Minutes{});
}

const std::string ME = "B12902001";

customer_orders::OrderRecord draftOrder(const std::string& orderedAt, int totalPaid) {
    customer_orders::OrderRecord order;
    order.studentId = ME;
    order.orderedAt = orderedAt;
    order.paymentMethod = payment::PaymentMethod::Cash;
    order.itemSubtotal = totalPaid;
    order.deliveryFee = 0;
    order.itemDiscount = 0;
    order.deliveryDiscount = 0;
    order.tip = 0;
    order.totalPaid = totalPaid;

    customer_orders::StoreOrder store;
    store.storeId = 1;
    store.storeName = "測試便當店";
    store.itemSubtotal = totalPaid;
    store.deliveryFee = 0;
    store.deliveryPayable = 0;
    store.itemDiscount = 0;
    store.tip = 0;
    store.totalPaid = totalPaid;
    store.items.push_back({101, "招牌便當", totalPaid, 1});
    order.stores.push_back(std::move(store));
    return order;
}

class CustomerOrdersFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_customer_orders_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        path_ = dir_ / "customer_orders.txt";
        catalog_.load(dir_ / "stores.txt");
        account::logout();
        ui::setLang(ui::Lang::Zh);
    }

    void TearDown() override {
        account::logout();
        std::filesystem::remove_all(dir_);
    }

    std::filesystem::path dir_;
    std::filesystem::path path_;
    menu::StoreCatalog catalog_;
};

TEST_F(CustomerOrdersFileTest, CreatesFileAddsPaidOrderAndReloads) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;

    const std::optional<int> id =
        store.add(draftOrder("2026-12-10 12:00", 180), error);
    ASSERT_TRUE(id.has_value()) << error;
    EXPECT_EQ(store.of(ME).size(), 1U);

    customer_orders::OrderStore reloaded;
    ASSERT_TRUE(reloaded.load(path_, error)) << error;
    EXPECT_NE(reloaded.find(*id), nullptr);
}

TEST_F(CustomerOrdersFileTest, RejectsInvalidOrderWithoutChangingStore) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;

    customer_orders::OrderRecord invalid = draftOrder("2026-12-10 12:00", 180);
    invalid.itemDiscount = 1;
    invalid.totalPaid = 179;
    EXPECT_FALSE(store.add(invalid, error).has_value());
    EXPECT_EQ(store.of(ME).size(), 0U);
}

TEST_F(CustomerOrdersFileTest, SummarizesDayWeekMonthAndBudgetThresholds) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;
    ASSERT_TRUE(store.add(draftOrder("2026-12-09 12:00", 100), error).has_value()) << error;
    ASSERT_TRUE(store.add(draftOrder("2026-12-10 12:00", 200), error).has_value()) << error;
    ASSERT_TRUE(store.setMonthlyBudget(ME, 500, error)) << error;

    customer_orders::SpendingSummary summary;
    ASSERT_TRUE(store.spendingSummary(ME, at("2026-12-10 18:00"), summary, error)) << error;
    EXPECT_EQ(summary.today, 200);
    EXPECT_EQ(summary.thisWeek, 300);
    EXPECT_EQ(summary.thisMonth, 300);
    EXPECT_EQ(store.budgetState(ME, 399), customer_orders::BudgetState::WithinLimit);
    EXPECT_EQ(store.budgetState(ME, 400), customer_orders::BudgetState::NearLimit);
    EXPECT_EQ(store.budgetState(ME, 500), customer_orders::BudgetState::LimitReached);
}

TEST_F(CustomerOrdersFileTest, MarksOnlyTheMatchingStoreCompleted) {
    customer_orders::OrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path_, error)) << error;
    const std::optional<int> orderId =
        store.add(draftOrder("2026-12-10 12:00", 180), error);
    ASSERT_TRUE(orderId.has_value()) << error;

    const customer_orders::OrderRecord* order = store.find(*orderId);
    ASSERT_NE(order, nullptr);
    ASSERT_FALSE(order->stores.empty());
    EXPECT_FALSE(store.markCompleted(order->stores.front().id, "B12902002", error));
    EXPECT_TRUE(store.markCompleted(order->stores.front().id, ME, error)) << error;
    EXPECT_EQ(store.find(*orderId)->stores.front().status, customer_orders::OrderStatus::Completed);
}

}  // namespace
