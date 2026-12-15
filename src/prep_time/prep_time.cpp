#include "prep_time/prep_time.h"

#include <map>
#include <sstream>

#include "common/input.h"
#include "common/safe_file.h"

namespace prep_time {

namespace {

std::filesystem::path& pathStorage() {
    static std::filesystem::path path = DEFAULT_PATH;
    return path;
}

// 讀出所有合法的「店家編號|分鐘」；格式不對或超出範圍的行直接略過
std::map<int, int> readAll() {
    std::map<int, int> result;
    // 整個檔案一次讀進來（讀不到就當作沒有設定）；另一個視窗用原子寫入，不會讀到寫一半的檔
    std::istringstream input(common::readFile(pathStorage()).value_or(""));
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
    const std::filesystem::path& path = pathStorage();
    // 上鎖後才讀檔再改：兩家店同時設定時，不會把對方剛存的設定蓋掉
    const auto lock = common::FileLock::acquire(path);
    if (!lock) {
        error = "備餐時間資料正在被另一個視窗使用，存檔失敗，請再試一次。";
        return false;
    }
    std::map<int, int> all = readAll();
    all[storeId] = minutes;

    std::ostringstream output;
    for (const auto& [id, value] : all) {
        output << id << '|' << value << '\n';
    }
    if (!common::writeFileAtomically(path, output.str())) {
        error = "無法寫入 " + path.string();
        return false;
    }
    return true;
}

}  // namespace prep_time
