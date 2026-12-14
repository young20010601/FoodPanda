#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "distance/distance.h"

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
