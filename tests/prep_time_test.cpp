#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "customer_orders/customer_orders.h"
#include "distance/distance.h"
#include "prep_time/prep_time.h"
#include "prep_time/screen.h"
#include "ui/widgets.h"

namespace {

// 每個測試用自己的暫存資料夾，跑完刪掉並換回預設路徑，不會碰到 repo 裡的 data/
class PrepTimeTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_prep_time_" +
                std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        prep_time::setDataPath(dir_ / "data" / "prep_times.txt");
        ui::setLang(ui::Lang::Zh);
        ui::setAnimationsEnabled(false);
    }
    void TearDown() override {
        prep_time::setDataPath(prep_time::DEFAULT_PATH);
        std::filesystem::remove_all(dir_);
    }

    std::filesystem::path dir_;
};

customer_orders::StoreOrder storeOrder(int storeId, customer_orders::OrderStatus status) {
    customer_orders::StoreOrder s;
    s.storeId = storeId;
    s.status = status;
    return s;
}

customer_orders::OrderRecord order(int id, const std::string& orderedAt,
                                   std::vector<customer_orders::StoreOrder> stores) {
    customer_orders::OrderRecord o;
    o.id = id;
    o.orderedAt = orderedAt;
    o.stores = std::move(stores);
    return o;
}

// 台灣時間字串換成 system_clock（UTC）時間點，用來比對
std::chrono::system_clock::time_point utc(int year, unsigned month, unsigned day, int hour, int minute) {
    return std::chrono::sys_days{std::chrono::year{year} / month / day} + std::chrono::hours{hour} +
           std::chrono::minutes{minute};
}

}  // namespace

TEST_F(PrepTimeTest, MissingFileMeansNotSet) {
    EXPECT_FALSE(prep_time::minutesOf(1).has_value());
}

TEST_F(PrepTimeTest, SavesAndOverwritesPerStore) {
    std::string error;
    ASSERT_TRUE(prep_time::setMinutes(1, 20, error));
    ASSERT_TRUE(prep_time::setMinutes(2, 35, error));
    ASSERT_TRUE(prep_time::setMinutes(1, 25, error));
    EXPECT_EQ(prep_time::minutesOf(1), 25);
    EXPECT_EQ(prep_time::minutesOf(2), 35);
    EXPECT_FALSE(prep_time::minutesOf(3).has_value());
}

// 8 家店同時各自設定備餐時間：每家的設定都在，沒有被別家蓋掉，也沒有留下鎖或暫存檔
TEST_F(PrepTimeTest, ConcurrentStoresKeepEverySetting) {
    std::vector<std::thread> stores;
    for (int id = 1; id <= 8; ++id) {
        stores.emplace_back([id] {
            for (int round = 0; round < 5; ++round) {
                std::string error;
                EXPECT_TRUE(prep_time::setMinutes(id, 10 + id, error)) << error;
            }
        });
    }
    for (auto& store : stores) {
        store.join();
    }
    for (int id = 1; id <= 8; ++id) {
        EXPECT_EQ(prep_time::minutesOf(id), 10 + id);
    }
    for (const auto& entry : std::filesystem::directory_iterator(prep_time::dataPath().parent_path())) {
        EXPECT_EQ(entry.path().filename(), "prep_times.txt");
    }
}

TEST_F(PrepTimeTest, RejectsOutOfRange) {
    std::string error;
    EXPECT_FALSE(prep_time::setMinutes(1, 0, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(prep_time::setMinutes(1, 121, error));
    EXPECT_TRUE(prep_time::setMinutes(1, 120, error));
    EXPECT_EQ(prep_time::minutesOf(1), 120);
}

TEST_F(PrepTimeTest, SkipsBrokenLines) {
    std::filesystem::create_directories(prep_time::dataPath().parent_path());
    std::ofstream(prep_time::dataPath()) << "abc\n2|xyz\n3|999\n4|30\n";
    EXPECT_FALSE(prep_time::minutesOf(2).has_value());
    EXPECT_FALSE(prep_time::minutesOf(3).has_value());
    EXPECT_EQ(prep_time::minutesOf(4), 30);
}

TEST_F(PrepTimeTest, DistanceEstimateUsesStorePrepTime) {
    distance::DistanceStore places(dir_ / "locations.txt", dir_ / "rules.txt");
    places.load();
    const distance::Location* origin = places.findLocation("台大總圖");
    ASSERT_NE(origin, nullptr);
    const distance::Estimate before = places.estimate(*origin, "公館", 1);

    std::string error;
    ASSERT_TRUE(prep_time::setMinutes(1, 30, error));
    const distance::Estimate after = places.estimate(*origin, "公館", 1);
    // 規則檔預設備餐 15 分，改成 30 分後三種時間都多 15 分
    EXPECT_EQ(after.walkMinutes - before.walkMinutes, 15);
    EXPECT_EQ(after.motorcycleMinutes - before.motorcycleMinutes, 15);
    // 沒設定的店不受影響
    EXPECT_EQ(places.estimate(*origin, "公館", 2).motorcycleMinutes, before.motorcycleMinutes);
}

TEST_F(PrepTimeTest, ArrivalWaitsForSlowestStore) {
    using customer_orders::OrderStatus;
    const customer_orders::OrderRecord o =
        order(7, "2026-12-13 12:00",
              {storeOrder(1, OrderStatus::Delivering), storeOrder(2, OrderStatus::Delivering)});
    const auto status = prep_time::arrivalOf({&o}, [](int storeId) { return storeId == 1 ? 20 : 35; });
    ASSERT_TRUE(status.has_value());
    EXPECT_EQ(status->orderId, 7);
    // 台灣 12:00 = UTC 04:00，再加最慢的 35 分
    EXPECT_EQ(status->arrival, utc(2026, 12, 13, 4, 35));
}

TEST_F(PrepTimeTest, ArrivalIgnoresReceivedStores) {
    using customer_orders::OrderStatus;
    const customer_orders::OrderRecord o =
        order(7, "2026-12-13 12:00",
              {storeOrder(1, OrderStatus::Delivering), storeOrder(2, OrderStatus::Completed)});
    const auto status = prep_time::arrivalOf({&o}, [](int storeId) { return storeId == 1 ? 20 : 35; });
    ASSERT_TRUE(status.has_value());
    EXPECT_EQ(status->arrival, utc(2026, 12, 13, 4, 20));
}

TEST_F(PrepTimeTest, ArrivalPicksLatestActiveOrder) {
    using customer_orders::OrderStatus;
    const customer_orders::OrderRecord older =
        order(3, "2026-12-13 11:00", {storeOrder(1, OrderStatus::Delivering)});
    const customer_orders::OrderRecord newer =
        order(5, "2026-12-13 12:00", {storeOrder(1, OrderStatus::Delivering)});
    const customer_orders::OrderRecord done = order(9, "2026-12-13 13:00", {storeOrder(1, OrderStatus::Completed)});
    const auto status = prep_time::arrivalOf({&newer, &done, &older}, [](int) { return 10; });
    ASSERT_TRUE(status.has_value());
    EXPECT_EQ(status->orderId, 5);
}

TEST_F(PrepTimeTest, NoActiveOrderMeansNoDelivery) {
    using customer_orders::OrderStatus;
    const customer_orders::OrderRecord done = order(9, "2026-12-13 13:00", {storeOrder(1, OrderStatus::Completed)});
    EXPECT_FALSE(prep_time::arrivalOf({}, [](int) { return 10; }).has_value());
    EXPECT_FALSE(prep_time::arrivalOf({&done}, [](int) { return 10; }).has_value());
}

TEST_F(PrepTimeTest, PaidOrdersAreNotDelivering) {
    const customer_orders::OrderRecord paid =
        order(9, "2026-12-13 13:00", {storeOrder(1, customer_orders::OrderStatus::Paid)});
    EXPECT_FALSE(prep_time::arrivalOf({&paid}, [](int) { return 10; }).has_value());
}

TEST_F(PrepTimeTest, LatestOrderWithUnavailableEstimateHasNoCountdown) {
    const customer_orders::OrderRecord active =
        order(9, "2026-12-13 13:00", {storeOrder(1, customer_orders::OrderStatus::Delivering)});
    EXPECT_FALSE(prep_time::arrivalOf(
                     {&active}, [](int) -> std::optional<int> { return std::nullopt; })
                     .has_value());
}

TEST_F(PrepTimeTest, ScreenRetriesBadInputThenSaves) {
    std::istringstream in("1\nabc\n200\n25\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    prep_time::runPrepTimeScreen(io, 1);
    EXPECT_EQ(prep_time::minutesOf(1), 25);
    const std::string text = out.str();
    std::size_t retries = 0;
    for (std::size_t at = text.find("請輸入 0～120"); at != std::string::npos; at = text.find("請輸入 0～120", at + 1)) {
        ++retries;
    }
    EXPECT_EQ(retries, 2u);
    EXPECT_NE(text.find("已更新為 25 分鐘"), std::string::npos);
}

TEST_F(PrepTimeTest, ScreenCancelKeepsOldValue) {
    std::string error;
    ASSERT_TRUE(prep_time::setMinutes(1, 18, error));
    std::istringstream in("1\n0\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    prep_time::runPrepTimeScreen(io, 1);
    EXPECT_EQ(prep_time::minutesOf(1), 18);
    EXPECT_NE(out.str().find("目前平均備餐時間：18 分鐘"), std::string::npos);
}

TEST_F(PrepTimeTest, ScreenWithoutStoreLoginShowsHint) {
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    prep_time::runPrepTimeScreen(io, std::nullopt);
    EXPECT_NE(out.str().find("請先登入店家帳號"), std::string::npos);
}
