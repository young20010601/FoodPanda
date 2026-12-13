#include "prep_time/prep_time.h"

#include <fstream>
#include <map>
#include <system_error>

#include "common/input.h"

namespace prep_time {

namespace {

std::filesystem::path& pathStorage() {
    static std::filesystem::path path = DEFAULT_PATH;
    return path;
}

// 讀出所有合法的「店家編號|分鐘」；格式不對或超出範圍的行直接略過
std::map<int, int> readAll() {
    std::map<int, int> result;
    std::ifstream input(pathStorage());
    while (const std::optional<std::string> line = common::readLine(input)) {
        const std::size_t bar = line->find('|');
        if (bar == std::string::npos) {
            continue;
        }
        const std::optional<int> storeId = common::parseInt(line->substr(0, bar));
        const std::optional<int> minutes = common::parseInt(line->substr(bar + 1));
        if (storeId && *storeId > 0 && minutes && *minutes >= MIN_MINUTES && *minutes <= MAX_MINUTES) {
            result[*storeId] = *minutes;
        }
    }
    return result;
}

}  // namespace

void setDataPath(const std::filesystem::path& path) {
    pathStorage() = path;
}

const std::filesystem::path& dataPath() {
    return pathStorage();
}

std::optional<int> minutesOf(int storeId) {
    const std::map<int, int> all = readAll();
    const auto found = all.find(storeId);
    if (found == all.end()) {
        return std::nullopt;
    }
    return found->second;
}

bool setMinutes(int storeId, int minutes, std::string& error) {
    if (storeId <= 0) {
        error = "店家編號不正確";
        return false;
    }
    if (minutes < MIN_MINUTES || minutes > MAX_MINUTES) {
        error = "備餐時間要在 " + std::to_string(MIN_MINUTES) + "～" + std::to_string(MAX_MINUTES) + " 分鐘";
        return false;
    }
    std::map<int, int> all = readAll();
    all[storeId] = minutes;

    const std::filesystem::path& path = pathStorage();
    if (path.has_parent_path()) {
        std::error_code ignored;
        std::filesystem::create_directories(path.parent_path(), ignored);
    }
    std::ofstream output(path);
    for (const auto& [id, value] : all) {
        output << id << '|' << value << '\n';
    }
    if (!output) {
        error = "無法寫入 " + path.string();
        return false;
    }
    return true;
}

}  // namespace prep_time
