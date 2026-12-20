#ifndef DISTANCE_DISTANCE_H
#define DISTANCE_DISTANCE_H

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace distance {

inline const std::filesystem::path LOCATION_DEFAULT_PATH = "data/distance_locations.txt";
inline const std::filesystem::path RULE_DEFAULT_PATH = "data/distance_rules.txt";
inline const std::filesystem::path PREFERENCE_DEFAULT_PATH = "data/distance_preferences.txt";

struct Location {
    std::string name;
    double latitude = 0.0;
    double longitude = 0.0;
};

struct Estimate {
    int distanceM = 0;
    int walkMinutes = 0;
    int bicycleMinutes = 0;
    int motorcycleMinutes = 0;
    int deliveryFee = 0;  // 依公尺數的舊規則，只剩測試用；畫面顯示的運費以 cart::checkoutDeliveryCharges 為準
};

class DistanceStore {
public:
    DistanceStore(const std::filesystem::path& locationPath = LOCATION_DEFAULT_PATH,
                  const std::filesystem::path& rulePath = RULE_DEFAULT_PATH);

    int load();
    const std::vector<Location>& locations() const { return locations_; }
    const Location* findLocation(const std::string& name) const;
    const Location* findStoreLocation(const std::string& storeArea, int storeId = 0) const;
    Estimate estimate(const Location& origin, const std::string& storeArea,
                      int storeId = 0) const;

private:
    std::filesystem::path locationPath_;
    std::filesystem::path rulePath_;
    std::vector<Location> locations_;
    std::vector<Location> storeLocations_;
    double walkKmh_ = 4.0;
    double bicycleKmh_ = 15.0;
    double motorcycleKmh_ = 25.0;
    int feeNearM_ = 700;
    int feeMiddleM_ = 1500;
    int feeNear_ = 15;
    int feeMiddle_ = 25;
    int feeFar_ = 35;
    int prepMinutes_ = 15;
};

void savePreference(const std::filesystem::path& path, const std::string& studentId,
                    const std::string& locationName);
std::string loadPreference(const std::filesystem::path& path, const std::string& studentId);
int haversineMeters(double fromLat, double fromLon, double toLat, double toLon);
std::string formatRoute(const std::string& originName,
                        const std::string& storeArea,
                        const std::string& storeName);
std::vector<std::string> formatMapDiagram(const Location& origin, const Location& destination);

}  // namespace distance

#endif
