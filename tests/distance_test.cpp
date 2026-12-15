#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "distance/distance.h"
#include "distance/screen.h"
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

TEST(DistanceTest, FormatsTextDeliveryRoute) {
    EXPECT_EQ(distance::formatRoute("台大總圖", "公館", "笑嘻嘻"),
              "台大總圖 → 公館 → 笑嘻嘻");
    EXPECT_EQ(distance::formatRoute("台大總圖", "", "笑嘻嘻"),
              "台大總圖 → 未知商圈 → 笑嘻嘻");
}

TEST(DistanceTest, FormatsVisibleMapDiagram) {
    const std::vector<std::string> map =
        distance::formatMapDiagram("台大總圖", "公館", "笑嘻嘻");
    ASSERT_EQ(map.size(), 7u);
    EXPECT_EQ(map[0], "[現在位置: 台大總圖]");
    EXPECT_EQ(map[3], "[商圈: 公館]");
    EXPECT_EQ(map[5], "        v");
    EXPECT_EQ(map[6], "[店家: 笑嘻嘻]");
}

TEST(DistanceTest, DistanceScreenRendersVisibleMapNodes) {
    ui::setAnimationsEnabled(false);
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};

    distance::runDistanceScreen(io);

    EXPECT_NE(out.str().find("[現在位置:"), std::string::npos);
    EXPECT_NE(out.str().find("[商圈:"), std::string::npos);
    EXPECT_NE(out.str().find("[店家:"), std::string::npos);
}
