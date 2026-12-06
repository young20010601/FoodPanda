#include "menu/menu.h"

#include <algorithm>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <system_error>

#include "common/input.h"
#include "ui/widgets.h"

namespace menu {

namespace {

constexpr char SEPARATOR = '|';
constexpr std::size_t STORE_FIELDS = 5;  // S|店家編號|店名|種類|商圈
constexpr std::size_t ITEM_FIELDS = 6;   // I|店家編號|餐點編號|名稱|價格|庫存
// 第一行 #defaults|N：已經匯入過 defaultStores() 的前 N 家
const std::string DEFAULTS_TAG = "#defaults";

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream stream(line);
    while (std::getline(stream, field, SEPARATOR)) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == SEPARATOR) {
        fields.emplace_back();  // getline 不會回傳最後一個空欄位
    }
    return fields;
}

}  // namespace

const std::vector<std::string>& categories() {
    static const std::vector<std::string> list = {"便當", "麵食", "速食", "飲料", "輕食", "甜點", "早餐", "火鍋"};
    return list;
}

bool isValidCategory(const std::string& category) {
    const auto& list = categories();
    return std::find(list.begin(), list.end(), category) != list.end();
}

bool isValidName(const std::string& name) {
    if (name.empty() || name.find_first_not_of(' ') == std::string::npos) {
        return false;
    }
    for (const char c : name) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == SEPARATOR || byte < 0x20 || byte == 0x7F) {
            return false;
        }
    }
    return ui::displayWidth(name) <= MAX_NAME_WIDTH;
}

int StoreCatalog::load(const std::filesystem::path& path) {
    path_ = path;
    stores_.clear();
    importedDefaults_ = 0;

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        stores_ = defaultStores();
        importedDefaults_ = stores_.size();
        save();  // 存不進去也沒關係，預設店家仍在記憶體裡可以用
        return 0;
    }

    std::ifstream file(path);
    std::set<int> itemIds;
    bool hasHeader = false;
    int skipped = 0;
    while (const auto line = common::readLine(file)) {
        if (line->empty()) {
            continue;
        }
        const auto f = split(*line);
        const auto id = f.size() > 1 ? common::parseInt(f[1]) : std::nullopt;
        if (f[0] == DEFAULTS_TAG && f.size() == 2 && id && *id >= 0 && !hasHeader) {
            importedDefaults_ = static_cast<std::size_t>(*id);
            hasHeader = true;
            continue;
        }
        if (f[0] == "S" && f.size() == STORE_FIELDS && id && *id > 0 && !findStore(*id) && isValidName(f[2]) &&
            !findStore(f[2]) && isValidCategory(f[3]) && isValidName(f[4])) {
            stores_.push_back({*id, f[2], f[3], f[4], {}});
            continue;
        }
        if (f[0] == "I" && f.size() == ITEM_FIELDS && id) {
            // 餐點要接在它的店家後面，店家那一行必須先出現
            const auto store = std::find_if(stores_.begin(), stores_.end(),
                                            [&id](const common::Store& s) { return s.id == *id; });
            const auto itemId = common::parseInt(f[2]);
            const auto price = common::parseInt(f[4]);
            const auto stock = common::parseInt(f[5]);
            if (store != stores_.end() && itemId && *itemId > 0 && !itemIds.contains(*itemId) && isValidName(f[3]) &&
                price && *price > 0 && *price <= MAX_PRICE && stock && *stock >= -1) {
                store->items.push_back({*itemId, f[3], *price, *stock});
                itemIds.insert(*itemId);
                continue;
            }
        }
        ++skipped;
    }
    // 程式裡的預設店家變多了（或是舊格式的檔案沒有記錄），把新的店家補進檔案
    if (addNewDefaults() > 0 || !hasHeader) {
        save();
    }
    return skipped;
}

int StoreCatalog::addNewDefaults() {
    const auto& defaults = defaultStores();
    const auto usesItemId = [this](int itemId) {
        for (const auto& s : stores_) {
            for (const auto& item : s.items) {
                if (item.id == itemId) {
                    return true;
                }
            }
        }
        return false;
    };
    int added = 0;
    for (std::size_t i = importedDefaults_; i < defaults.size(); ++i) {
        const common::Store& store = defaults[i];
        // 店家編號、店名或任何一個餐點編號已經被用掉，就不補這家，免得資料打架
        const bool conflict = findStore(store.id) || findStore(store.name) ||
                              std::any_of(store.items.begin(), store.items.end(),
                                          [&usesItemId](const common::MenuItem& item) { return usesItemId(item.id); });
        if (!conflict) {
            stores_.push_back(store);
            ++added;
        }
    }
    importedDefaults_ = std::max(importedDefaults_, defaults.size());
    return added;
}

bool StoreCatalog::save() const {
    if (path_.empty()) {
        return false;
    }
    std::error_code ec;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
    }
    std::ofstream file(path_);
    if (!file) {
        return false;
    }
    file << DEFAULTS_TAG << SEPARATOR << importedDefaults_ << '\n';
    for (const auto& s : stores_) {
        file << 'S' << SEPARATOR << s.id << SEPARATOR << s.name << SEPARATOR << s.category << SEPARATOR << s.area
             << '\n';
        for (const auto& item : s.items) {
            file << 'I' << SEPARATOR << s.id << SEPARATOR << item.id << SEPARATOR << item.name << SEPARATOR
                 << item.price << SEPARATOR << item.stock << '\n';
        }
    }
    return static_cast<bool>(file);
}

const common::Store* StoreCatalog::findStore(const std::string& name) const {
    const auto it = std::find_if(stores_.begin(), stores_.end(), [&name](const common::Store& s) { return s.name == name; });
    return it == stores_.end() ? nullptr : &*it;
}

const common::Store* StoreCatalog::findStore(int id) const {
    const auto it = std::find_if(stores_.begin(), stores_.end(), [id](const common::Store& s) { return s.id == id; });
    return it == stores_.end() ? nullptr : &*it;
}

std::vector<const common::Store*> StoreCatalog::storesIn(const std::string& category) const {
    std::vector<const common::Store*> list;
    for (const auto& s : stores_) {
        if (s.category == category) {
            list.push_back(&s);
        }
    }
    return list;
}

}  // namespace menu
