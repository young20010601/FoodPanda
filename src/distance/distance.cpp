#include "distance/distance.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "common/safe_file.h"
#include "prep_time/prep_time.h"

namespace distance {

namespace {
int minutesFor(double meters, double speedKmh, int prepMinutes) {
    if (meters <= 0.0) {
        return prepMinutes;
    }
    const double roadMeters = meters * 1.25;
    const double travelMinutes = roadMeters / (speedKmh * 1000.0 / 60.0);
    return prepMinutes + static_cast<int>(std::ceil(travelMinutes));
}

void createLocationsFile(const std::filesystem::path& path) {
    // 兩個視窗可能同時啟動、同時建立預設檔：原子寫入，另一個視窗不會讀到寫一半的檔
    std::filesystem::create_directories(path.parent_path());
    common::writeFileAtomically(path, "L|台大總圖|25.017622|121.539510\n"
                                      "A|公館|25.013200|121.534500\n"
                                      "A|溫州街|25.020500|121.533800\n"
                                      "A|118巷|25.020100|121.535800\n");
}

Location parseLocation(const std::string& line) {
    std::string type;
    std::string name;
    std::string lat;
    std::string lon;
    std::istringstream input(line);
    std::getline(input, type, '|');
    std::getline(input, name, '|');
    std::getline(input, lat, '|');
    std::getline(input, lon, '|');
    Location result;
    result.name = name;
    try {
        result.latitude = std::stod(lat);
        result.longitude = std::stod(lon);
    } catch (...) {
        result.latitude = 0.0;
        result.longitude = 0.0;
    }
    return result;
}

void createRulesFile(const std::filesystem::path& path) {
    if (std::filesystem::exists(path)) {
        return;
    }
    std::filesystem::create_directories(path.parent_path());
    common::writeFileAtomically(path, "R|4|15|25|700|1500|15|25|35|15\n");
}

}  // namespace

int haversineMeters(double fromLat, double fromLon, double toLat, double toLon) {
    constexpr double EARTH_RADIUS_M = 6371000.0;
    constexpr double PI = 3.14159265358979323846;
    const double lat1 = fromLat * PI / 180.0;
    const double lat2 = toLat * PI / 180.0;
    const double deltaLat = (toLat - fromLat) * PI / 180.0;
    const double deltaLon = (toLon - fromLon) * PI / 180.0;
    const double sinLat = std::sin(deltaLat / 2.0);
    const double sinLon = std::sin(deltaLon / 2.0);
    const double a = sinLat * sinLat + std::cos(lat1) * std::cos(lat2) * sinLon * sinLon;
    return static_cast<int>(EARTH_RADIUS_M * 2.0 * std::atan2(std::sqrt(a), std::sqrt(1.0 - a)));
}

DistanceStore::DistanceStore(const std::filesystem::path& locationPath,
                             const std::filesystem::path& rulePath)
    : locationPath_(locationPath), rulePath_(rulePath) {
}

int DistanceStore::load() {
    locations_.clear();
    storeLocations_.clear();
    if (!std::filesystem::exists(locationPath_)) {
        createLocationsFile(locationPath_);
    }
    createRulesFile(rulePath_);

    std::ifstream ruleInput(rulePath_);
    std::string ruleLine;
    if (std::getline(ruleInput, ruleLine)) {
        std::vector<std::string> fields;
        std::string field;
        std::istringstream ruleStream(ruleLine);
        while (std::getline(ruleStream, field, '|')) {
            fields.push_back(field);
        }
        if (fields.size() == 10 && fields[0] == "R") {
            try {
                walkKmh_ = std::stod(fields[1]);
                bicycleKmh_ = std::stod(fields[2]);
                motorcycleKmh_ = std::stod(fields[3]);
                feeNearM_ = std::stoi(fields[4]);
                feeMiddleM_ = std::stoi(fields[5]);
                feeNear_ = std::stoi(fields[6]);
                feeMiddle_ = std::stoi(fields[7]);
                feeFar_ = std::stoi(fields[8]);
                prepMinutes_ = std::stoi(fields[9]);
                if (walkKmh_ <= 0.0 || bicycleKmh_ <= 0.0 || motorcycleKmh_ <= 0.0 ||
                    feeNearM_ <= 0 || feeMiddleM_ <= feeNearM_ ||
                    feeNear_ < 0 || feeMiddle_ < 0 || feeFar_ < 0 || prepMinutes_ < 0) {
                    throw std::invalid_argument("invalid distance rules");
                }
            } catch (...) {
                walkKmh_ = 4.0;
                bicycleKmh_ = 15.0;
                motorcycleKmh_ = 25.0;
                feeNearM_ = 700;
                feeMiddleM_ = 1500;
                feeNear_ = 15;
                feeMiddle_ = 25;
                feeFar_ = 35;
                prepMinutes_ = 15;
            }
        }
    }

    std::ifstream input(locationPath_);
    if (!input) {
        return -1;
    }
    int skipped = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty()) {
            continue;
        }
        const std::size_t first = line.find('|');
        if (first == std::string::npos) {
            ++skipped;
            continue;
        }
        const std::string type = line.substr(0, first);
        const Location location = parseLocation(line);
        if (location.name.empty() || location.latitude == 0.0 || location.longitude == 0.0) {
            ++skipped;
        } else if (type == "L" || type == "A") {
            locations_.push_back(location);
        } else if (type == "S") {
            storeLocations_.push_back(location);
        } else {
            ++skipped;
        }
    }
    return skipped;
}

const Location* DistanceStore::findLocation(const std::string& name) const {
    for (const Location& location : locations_) {
        if (location.name == name) {
            return &location;
        }
    }
    return nullptr;
}

Estimate DistanceStore::estimate(const Location& origin, const std::string& storeArea,
                                 int storeId) const {
    const Location* destination = nullptr;
    for (const Location& location : storeLocations_) {
        if (location.name == std::to_string(storeId)) {
            destination = &location;
            break;
        }
    }
    if (destination == nullptr) {
        destination = findLocation(storeArea);
    }
    if (destination == nullptr) {
        destination = findLocation("台大總圖");
    }

    Estimate result;
    if (destination == nullptr) {
        return result;
    }
    result.distanceM = haversineMeters(origin.latitude, origin.longitude,
                                       destination->latitude, destination->longitude);
    // 店家在後台設定過備餐時間就用店家的值，沒設定沿用規則檔的備餐分鐘
    const int prepMinutes = prep_time::minutesOf(storeId).value_or(prepMinutes_);
    result.walkMinutes = minutesFor(static_cast<double>(result.distanceM), walkKmh_, prepMinutes);
    result.bicycleMinutes = minutesFor(static_cast<double>(result.distanceM), bicycleKmh_, prepMinutes);
    result.motorcycleMinutes = minutesFor(static_cast<double>(result.distanceM), motorcycleKmh_, prepMinutes);
    if (result.distanceM <= feeNearM_) {
        result.deliveryFee = feeNear_;
    } else if (result.distanceM <= feeMiddleM_) {
        result.deliveryFee = feeMiddle_;
    } else {
        result.deliveryFee = feeFar_;
    }
    return result;
}

void savePreference(const std::filesystem::path& path, const std::string& studentId,
                    const std::string& locationName) {
    if (studentId.empty()) {
        return;
    }
    // 上鎖後才讀檔再寫回：兩個視窗同時存各自的位置時，不會把對方的設定蓋掉。
    // 搶不到鎖時這次不存（跟原本寫不進去一樣，下次選位置時再存）
    const auto lock = common::FileLock::acquire(path);
    if (!lock) {
        return;
    }
    std::vector<std::pair<std::string, std::string>> values;
    std::istringstream input(common::readFile(path).value_or(""));
    std::string line;
    while (std::getline(input, line)) {
        const std::size_t separator = line.find('|');
        if (separator == std::string::npos) {
            continue;
        }
        const std::string id = line.substr(0, separator);
        const std::string name = line.substr(separator + 1);
        if (id != studentId) {
            values.push_back({id, name});
        }
    }
    values.push_back({studentId, locationName});

    std::ostringstream out;
    for (const auto& value : values) {
        out << value.first << '|' << value.second << '\n';
    }
    common::writeFileAtomically(path, out.str());
}

std::string loadPreference(const std::filesystem::path& path, const std::string& studentId) {
    if (studentId.empty()) {
        return "台大總圖";
    }
    std::istringstream input(common::readFile(path).value_or(""));  // 整個檔一次讀進來
    std::string line;
    while (std::getline(input, line)) {
        const std::size_t separator = line.find('|');
        if (separator != std::string::npos && line.substr(0, separator) == studentId) {
            return line.substr(separator + 1);
        }
    }
    return "台大總圖";
}

}  // namespace distance
