#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <functional>
#include <regex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "account/account.h"
#include "customer_orders/customer_orders.h"
#include "distance/distance.h"
#include "distance/screen.h"
#include "common/safe_file.h"
#include "menu/screen.h"
#include "payment/payment.h"
#include "ui/app.h"
#include "ui/widgets.h"

TEST(DistanceTest, HaversineReturnsZeroForSamePoint) {
    EXPECT_EQ(distance::haversineMeters(25.017622, 121.539510,
                                       25.017622, 121.539510),
              0);
}

TEST(DistanceTest, LoadsDefaultsAndEstimatesFallbackArea) {
    const std::filesystem::path locationPath =
        std::filesystem::temp_directory_path() / "foodpanda_distance_locations_test.txt";
    const std::filesystem::path rulePath =
        std::filesystem::temp_directory_path() / "foodpanda_distance_rules_test.txt";
    std::filesystem::remove(locationPath);
    std::filesystem::remove(rulePath);

    distance::DistanceStore store(locationPath, rulePath);
    EXPECT_GE(store.load(), 0);
    const distance::Location* origin = store.findLocation("台大總圖");
    ASSERT_NE(origin, nullptr);
    const distance::Estimate estimate = store.estimate(*origin, "公館", 1);

    EXPECT_GT(estimate.distanceM, 0);
    EXPECT_GT(estimate.walkMinutes, 15);
    EXPECT_GT(estimate.bicycleMinutes, 15);
    EXPECT_GT(estimate.motorcycleMinutes, 15);
    EXPECT_GE(estimate.deliveryFee, 15);

    std::filesystem::remove(locationPath);
    std::filesystem::remove(rulePath);
}

TEST(DistanceTest, FindsPreciseStoreThenAreaThenDefaultMapPoint) {
    const std::filesystem::path locationPath =
        std::filesystem::temp_directory_path() / "foodpanda_distance_store_locations_test.txt";
    const std::filesystem::path rulePath =
        std::filesystem::temp_directory_path() / "foodpanda_distance_store_rules_test.txt";
    {
        std::ofstream output(locationPath);
        output << "L|台大總圖|25.017622|121.539510\n";
        output << "A|公館|25.013200|121.534500\n";
        output << "S|7|25.014000|121.535000\n";
    }
    std::filesystem::remove(rulePath);

    distance::DistanceStore store(locationPath, rulePath);
    EXPECT_EQ(store.load(), 0);
    const distance::Location* precise = store.findStoreLocation("公館", 7);
    ASSERT_NE(precise, nullptr);
    EXPECT_DOUBLE_EQ(precise->latitude, 25.014000);
    EXPECT_EQ(precise->name, "7");
    const distance::Location* area = store.findStoreLocation("公館", 8);
    ASSERT_NE(area, nullptr);
    EXPECT_EQ(area->name, "公館");
    const distance::Location* fallback = store.findStoreLocation("未知", 8);
    ASSERT_NE(fallback, nullptr);
    EXPECT_EQ(fallback->name, "台大總圖");

    std::filesystem::remove(locationPath);
    std::filesystem::remove(rulePath);
}

TEST(DistanceTest, SavesAndLoadsPreferenceByStudentId) {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "foodpanda_distance_preferences_test.txt";
    std::filesystem::remove(path);

    distance::savePreference(path, "B12902001", "公館");
    distance::savePreference(path, "B12902002", "118巷");
    EXPECT_EQ(distance::loadPreference(path, "B12902001"), "公館");
    EXPECT_EQ(distance::loadPreference(path, "B12902002"), "118巷");
    EXPECT_EQ(distance::loadPreference(path, "UNKNOWN"), "台大總圖");

    std::filesystem::remove(path);
}

// 8 個視窗同時各存自己的位置：每個人的設定都在，沒有被別人蓋掉
TEST(DistanceTest, ConcurrentWindowsKeepEveryPreference) {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "foodpanda_distance_concurrent_test.txt";
    std::filesystem::remove(path);
    std::vector<std::thread> windows;
    for (int w = 0; w < 8; ++w) {
        windows.emplace_back([&path, w] {
            for (int round = 0; round < 5; ++round) {
                distance::savePreference(path, "B1290200" + std::to_string(w), w % 2 == 0 ? "公館" : "118巷");
            }
        });
    }
    for (auto& window : windows) {
        window.join();
    }
    for (int w = 0; w < 8; ++w) {
        EXPECT_EQ(distance::loadPreference(path, "B1290200" + std::to_string(w)), w % 2 == 0 ? "公館" : "118巷");
    }
    std::filesystem::remove(path);
}

TEST(DistanceTest, FormatsTextDeliveryRoute) {
    EXPECT_EQ(distance::formatRoute("台大總圖", "公館", "笑嘻嘻"),
              "台大總圖 → 公館 → 笑嘻嘻");
    EXPECT_EQ(distance::formatRoute("台大總圖", "", "笑嘻嘻"),
              "台大總圖 → 未知商圈 → 笑嘻嘻");
}

TEST(DistanceTest, PlotsCoordinatesWithNorthUpAndEastRight) {
    const distance::Location start{"start", 25.0, 121.0};
    const auto checkDirection = [&start](const distance::Location& destination, bool north, bool east) {
        const std::vector<std::string> map = distance::formatMapDiagram(start, destination);
        std::pair<int, int> startPosition{-1, -1};
        std::pair<int, int> destinationPosition{-1, -1};
        for (std::size_t row = 0; row < map.size(); ++row) {
            const std::size_t startColumn = map[row].find('S');
            if (startColumn != std::string::npos) {
                startPosition = {static_cast<int>(row), static_cast<int>(startColumn)};
            }
            const std::size_t destinationColumn = map[row].find('D');
            if (destinationColumn != std::string::npos) {
                destinationPosition = {static_cast<int>(row), static_cast<int>(destinationColumn)};
            }
        }
        ASSERT_GE(startPosition.first, 0);
        ASSERT_GE(destinationPosition.first, 0);
        EXPECT_EQ(destinationPosition.first < startPosition.first, north);
        EXPECT_EQ(destinationPosition.second > startPosition.second, east);
        EXPECT_NE(map.front().find('N'), std::string::npos);
        EXPECT_NE(map[1].find('^'), std::string::npos);
        EXPECT_NE(map[2].find('+'), std::string::npos);
    };

    checkDirection({"northeast", 25.01, 121.01}, true, true);
    checkDirection({"northwest", 25.01, 120.99}, true, false);
    checkDirection({"southwest", 24.99, 120.99}, false, false);
    checkDirection({"southeast", 24.99, 121.01}, false, true);
}

TEST(DistanceTest, MarksOverlappingCoordinatesAsSharedPoint) {
    const distance::Location samePoint{"same", 25.0, 121.0};
    const std::vector<std::string> map = distance::formatMapDiagram(samePoint, samePoint);
    bool sharedMarkerFound = false;
    for (const std::string& row : map) {
        sharedMarkerFound = sharedMarkerFound || row.find('X') != std::string::npos;
    }
    EXPECT_TRUE(sharedMarkerFound);
}

TEST(DistanceTest, DistanceScreenRendersVisibleMapNodes) {
    ui::setAnimationsEnabled(false);
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};

    distance::runDistanceScreen(io);

    EXPECT_NE(out.str().find("S 起點："), std::string::npos);
    EXPECT_NE(out.str().find("D 店家："), std::string::npos);
    EXPECT_NE(out.str().find("座標示意直線，非實際道路"), std::string::npos);
    EXPECT_NE(out.str().find("北方朝上"), std::string::npos);
}

// 店家在另一個視窗接單後，顧客打開外送地圖就看得到這家店外送中
TEST(DistanceTest, MapSeesOrderAcceptedInOtherWindow) {
    ui::setAnimationsEnabled(false);
    ui::setLang(ui::Lang::Zh);
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "foodpanda_distance_map_refresh";
    std::filesystem::remove_all(dir);
    std::string error;
    ASSERT_TRUE(customer_orders::orders().load(dir / "customer_orders.txt", error)) << error;
    customer_orders::OrderRecord order;
    order.studentId = "B12902001";
    order.orderedAt = "2026-12-15 12:00";
    order.paymentMethod = payment::PaymentMethod::Cash;
    order.itemSubtotal = 100;
    order.totalPaid = 100;
    customer_orders::StoreOrder storeOrder;
    storeOrder.storeId = 1;
    storeOrder.storeName = "地圖測試便當店";
    storeOrder.itemSubtotal = 100;
    storeOrder.totalPaid = 100;
    storeOrder.items.push_back({101, "雞腿便當", 100, 1});
    order.stores.push_back(storeOrder);
    const std::optional<int> id = customer_orders::orders().add(order, error);
    ASSERT_TRUE(id.has_value()) << error;
    const int storeOrderId = customer_orders::orders().find(*id)->stores.front().id;

    customer_orders::OrderStore storeWindow;  // 店家的視窗
    ASSERT_TRUE(storeWindow.load(dir / "customer_orders.txt", error)) << error;
    ASSERT_TRUE(storeWindow.markDelivering(storeOrderId, 1, error)) << error;

    account::setCurrentUser({"B12902001", "示範同學", "資工系"});
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    distance::runDistanceScreen(io);
    account::logout();

    EXPECT_NE(out.str().find("外送中的店家"), std::string::npos);
    EXPECT_NE(out.str().find("地圖測試便當店"), std::string::npos);
    std::filesystem::remove_all(dir);
}

namespace {

std::string locationPlain(const std::string& text) { return std::regex_replace(text, std::regex("\x1b\\[[0-9;]*m"), ""); }

// 首頁左上「📍 名稱 ▾」裡的名稱
std::string homeLocation(const ui::Block& screen) {
    for (const auto& line : screen) {
        const std::string text = locationPlain(line);
        const std::size_t start = text.find("📍 ");
        if (start != std::string::npos) {
            const std::size_t from = start + std::string("📍 ").size();
            return text.substr(from, text.find(" ▾", from) - from);
        }
    }
    return "";
}

std::string homeLocation() {
    ui::Hotkeys keys;
    return homeLocation(ui::renderFrontend(keys));
}

// 距離設定頁（外送地圖）上的「起點：名稱」
std::string distancePageOrigin() {
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    distance::runDistanceScreen(io);
    const std::string text = locationPlain(out.str());
    const std::size_t start = text.find("起點：");
    if (start == std::string::npos) {
        return "";
    }
    const std::size_t from = start + std::string("起點：").size();
    return text.substr(from, text.find_first_of(" │\n", from) - from);
}

// 在空的暫存資料夾裡跑：distance 用相對路徑 data/...，不會動到真正的 data/
struct LocationFixture {
    std::filesystem::path old;
    std::filesystem::path dir;
    explicit LocationFixture(const std::string& name)
        : old(std::filesystem::current_path()), dir(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        std::filesystem::current_path(dir);
        ui::setLang(ui::Lang::Zh);
        ui::setAnimationsEnabled(false);
        menu::registerMenuFeature();  // 暫存資料夾裡的 data/stores.txt（預設店家）
        distance::registerDistanceFeature();
    }
    ~LocationFixture() {
        account::logout();
        ui::setLocationProvider({});
        menu::setHomeDistanceProvider({});
        ui::setAnimationsEnabled(true);
        std::filesystem::current_path(old);
        std::filesystem::remove_all(dir);
    }
};

}  // namespace

// 首頁 📍：沒設定（檔案不存在）顯示台大總圖；設定後跟距離設定頁的起點一樣；兩個顧客互不影響
TEST(HomeLocationTest, ShowsSavedLocationLikeDistancePage) {
    LocationFixture fixture("foodpanda_home_location");
    EXPECT_EQ(homeLocation(), "台大總圖");  // 沒登入
    account::setCurrentUser({"B12902041", "顧客甲", "資工系"});
    EXPECT_FALSE(std::filesystem::exists(distance::PREFERENCE_DEFAULT_PATH));
    EXPECT_EQ(homeLocation(), "台大總圖");  // 檔案不存在
    EXPECT_EQ(distancePageOrigin(), "台大總圖");

    distance::savePreference(distance::PREFERENCE_DEFAULT_PATH, "B12902041", "公館");
    distance::savePreference(distance::PREFERENCE_DEFAULT_PATH, "B12902042", "118巷");
    EXPECT_EQ(homeLocation(), "公館");
    EXPECT_EQ(distancePageOrigin(), "公館");
    account::setCurrentUser({"B12902042", "顧客乙", "資工系"});
    EXPECT_EQ(homeLocation(), "118巷");
    EXPECT_EQ(distancePageOrigin(), "118巷");
    account::setCurrentUser({"B12902043", "顧客丙", "資工系"});  // 沒設定過
    EXPECT_EQ(homeLocation(), "台大總圖");
}

// 檔案是空的、有壞行、存的位置不在清單裡：跟距離設定頁一樣退回台大總圖，不會當掉
TEST(HomeLocationTest, EmptyOrBrokenPreferenceFallsBackToDefault) {
    LocationFixture fixture("foodpanda_home_location_broken");
    account::setCurrentUser({"B12902044", "顧客甲", "資工系"});
    std::filesystem::create_directories("data");
    ASSERT_TRUE(common::writeFileAtomically(distance::PREFERENCE_DEFAULT_PATH, ""));
    EXPECT_EQ(homeLocation(), "台大總圖");
    ASSERT_TRUE(common::writeFileAtomically(distance::PREFERENCE_DEFAULT_PATH,
                                            "沒有分隔符號的壞行\n|\nB12902044|月球基地\nB12902045|溫州街\n"));
    EXPECT_EQ(homeLocation(), "台大總圖");
    EXPECT_EQ(distancePageOrigin(), "台大總圖");
    account::setCurrentUser({"B12902045", "顧客乙", "資工系"});
    EXPECT_EQ(homeLocation(), "溫州街");  // 壞行不影響別人的設定
    EXPECT_EQ(distancePageOrigin(), "溫州街");
}

// 另一個視窗改了位置，首頁直接按 Enter 就更新
TEST(HomeLocationTest, BlankEnterShowsLocationChangedInOtherWindow) {
    LocationFixture fixture("foodpanda_home_location_refresh");
    account::setCurrentUser({"B12902046", "顧客甲", "資工系"});
    distance::savePreference(distance::PREFERENCE_DEFAULT_PATH, "B12902046", "公館");
    std::istringstream in("\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::vector<std::string> frames;
    ui::runHome(io, [&](ui::Hotkeys& keys) {
        ui::Block screen = ui::renderFrontend(keys);
        frames.push_back(homeLocation(screen));
        if (frames.size() == 1) {
            distance::savePreference(distance::PREFERENCE_DEFAULT_PATH, "B12902046", "溫州街");  // 另一個視窗
        }
        return screen;
    }, {"首頁", "Home"});
    ASSERT_EQ(frames.size(), 2u);
    EXPECT_EQ(frames[0], "公館");
    EXPECT_EQ(frames[1], "溫州街");
}

namespace {

// 一段首頁文字裡第一張推薦卡的距離：「外送 $15 · 658 m」是 658，「外送 $15 · 就在附近」是 0，找不到是 -1
int cardMetersIn(const std::string& text) {
    std::smatch match;
    if (!std::regex_search(text, match, std::regex("外送 \\$\\d+ · (就在附近|(\\d+) m)"))) {
        return -1;
    }
    return match[2].matched ? std::stoi(match[2].str()) : 0;
}

// 首頁第一張推薦卡（便當類第一家）的距離：「外送 $15 · 658 m」裡的 658
int firstCardMeters() {
    ui::Hotkeys keys;
    std::string text;
    for (const auto& line : ui::renderFrontend(keys)) {
        text += locationPlain(line) + "\n";
    }
    return cardMetersIn(text);
}

// 距離設定頁（沒有外送中的訂單時）列出便當類第一家店：「店名：658 m｜步行…」
int distancePageMeters(const std::string& storeName) {
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    distance::runDistanceScreen(io);
    std::smatch match;
    const std::string text = locationPlain(out.str());
    return std::regex_search(text, match, std::regex(storeName + "：(\\d+) m")) ? std::stoi(match[1].str()) : -1;
}

const common::Store& firstBento() { return *menu::catalog().storesIn("便當").front(); }

}  // namespace

// 推薦卡的距離跟距離設定頁一樣（同一個起點、同一家店）；換位置、換顧客各算各的
TEST(HomeDistanceTest, CardDistanceMatchesDistancePage) {
    LocationFixture fixture("foodpanda_home_distance");
    const std::string store = firstBento().name;
    const int fromLibrary = firstCardMeters();
    EXPECT_GT(fromLibrary, 0);
    EXPECT_EQ(fromLibrary, distancePageMeters(store));  // 沒登入：台大總圖

    distance::savePreference(distance::PREFERENCE_DEFAULT_PATH, "B12902061", "公館");
    distance::savePreference(distance::PREFERENCE_DEFAULT_PATH, "B12902062", "118巷");
    account::setCurrentUser({"B12902061", "顧客甲", "資工系"});
    const int fromGongguan = firstCardMeters();
    EXPECT_EQ(fromGongguan, distancePageMeters(store));
    EXPECT_NE(fromGongguan, fromLibrary);
    account::setCurrentUser({"B12902062", "顧客乙", "資工系"});
    const int fromLane = firstCardMeters();
    EXPECT_EQ(fromLane, distancePageMeters(store));
    EXPECT_NE(fromLane, fromGongguan);
    account::setCurrentUser({"B12902061", "顧客甲", "資工系"});
    EXPECT_EQ(firstCardMeters(), fromGongguan);  // 乙的設定不影響甲
}

// 位置清單檔是空的或全是壞行：算不出距離，推薦卡沿用原本依商圈估算的距離，不會當掉
TEST(HomeDistanceTest, BrokenOrEmptyLocationFileFallsBackToAreaEstimate) {
    LocationFixture fixture("foodpanda_home_distance_broken");
    const int areaEstimate = menu::homeCards(menu::catalog()).front().distanceM;  // 原本的顯示方式
    std::filesystem::create_directories("data");
    ASSERT_TRUE(common::writeFileAtomically(distance::LOCATION_DEFAULT_PATH, ""));
    EXPECT_EQ(firstCardMeters(), areaEstimate);
    ASSERT_TRUE(common::writeFileAtomically(distance::LOCATION_DEFAULT_PATH,
                                            "壞掉的一行\nL|台大總圖|不是數字|121.5\nX|奇怪|1|2\n"));
    ASSERT_TRUE(common::writeFileAtomically(distance::RULE_DEFAULT_PATH, "R|壞|掉\n"));
    account::setCurrentUser({"B12902063", "顧客甲", "資工系"});
    EXPECT_EQ(firstCardMeters(), areaEstimate);
    // 位置檔被刪掉：distance 會重建預設檔，又算得出距離
    std::filesystem::remove(distance::LOCATION_DEFAULT_PATH);
    EXPECT_EQ(firstCardMeters(), distancePageMeters(firstBento().name));
}

// 另一個視窗改了位置，首頁直接按 Enter，推薦卡的距離跟著變
TEST(HomeDistanceTest, BlankEnterUpdatesCardDistance) {
    LocationFixture fixture("foodpanda_home_distance_refresh");
    account::setCurrentUser({"B12902064", "顧客甲", "資工系"});
    distance::savePreference(distance::PREFERENCE_DEFAULT_PATH, "B12902064", "公館");
    const int before = firstCardMeters();
    distance::savePreference(distance::PREFERENCE_DEFAULT_PATH, "B12902064", "118巷");
    const int expectedAfter = firstCardMeters();
    distance::savePreference(distance::PREFERENCE_DEFAULT_PATH, "B12902064", "公館");
    ASSERT_NE(before, expectedAfter);

    std::istringstream in("\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::vector<int> frames;
    ui::runHome(io, [&](ui::Hotkeys& keys) {
        ui::Block screen = ui::renderFrontend(keys);
        std::string text;
        for (const auto& line : screen) {
            text += locationPlain(line) + "\n";
        }
        frames.push_back(cardMetersIn(text));
        if (frames.size() == 1) {
            distance::savePreference(distance::PREFERENCE_DEFAULT_PATH, "B12902064", "118巷");  // 另一個視窗
        }
        return screen;
    }, {"首頁", "Home"});
    ASSERT_EQ(frames.size(), 2u);
    EXPECT_EQ(frames[0], before);
    EXPECT_EQ(frames[1], expectedAfter);
}

// 顧客設定的位置就是店家那一區（距離 0 m）：推薦卡顯示「就在附近」，距離設定頁照樣顯示「0 m」（只改首頁的顯示）
TEST(HomeDistanceTest, ZeroMetersShowsNearbyOnlyOnHomeCard) {
    LocationFixture fixture("foodpanda_home_distance_nearby");
    const common::Store& store = firstBento();
    distance::savePreference(distance::PREFERENCE_DEFAULT_PATH, "B12902065", store.area);
    account::setCurrentUser({"B12902065", "顧客甲", "資工系"});
    ui::Hotkeys keys;
    std::string home;
    for (const auto& line : ui::renderFrontend(keys)) {
        home += locationPlain(line) + "\n";
    }
    EXPECT_NE(home.find("外送 $15 · 就在附近"), std::string::npos) << home;
    EXPECT_EQ(home.find(" · 0 m"), std::string::npos);
    EXPECT_EQ(distancePageMeters(store.name), 0);  // 距離設定頁沒變：還是「0 m」
    account::logout();                              // 台大總圖：不是 0，照原本顯示公尺
    EXPECT_GT(firstCardMeters(), 0);
}
