#include "menu/menu.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <optional>
#include <set>
#include <sstream>
#include <system_error>

#include "common/input.h"
#include "common/safe_file.h"
#include "ui/widgets.h"

namespace menu {

namespace {

constexpr char SEPARATOR = '|';
constexpr std::size_t STORE_FIELDS = 5;  // S|店家編號|店名|種類|商圈
constexpr std::size_t ITEM_FIELDS = 6;   // I|店家編號|餐點編號|名稱|價格|庫存
constexpr std::size_t EDITED_FIELDS = 2; // E|店家編號（這家店在後台改過）
constexpr std::size_t SALE_FIELDS = 3;   // D|餐點編號|原價（這道餐點正在特價，I 行的價格是特價）
// 第一行 #defaults|N|指紋：已經匯入過 defaultStores() 的前 N 家，以及當時預設店家表的指紋
// （舊檔案的第一行只有 #defaults|N，沒有指紋，讀檔時視為指紋不同）
const std::string DEFAULTS_TAG = "#defaults";

// FNV-1a 64 位元雜湊的常數，演算法出處：
// Fowler–Noll–Vo hash function，http://www.isthe.com/chongo/tech/comp/fnv/
constexpr std::uint64_t FNV_OFFSET = 14695981039346656037ULL;
constexpr std::uint64_t FNV_PRIME = 1099511628211ULL;

// 一家店和它的餐點寫成資料檔的格式（存檔和算指紋共用）
void writeStore(std::ostream& out, const common::Store& s) {
    out << 'S' << SEPARATOR << s.id << SEPARATOR << s.name << SEPARATOR << s.category << SEPARATOR << s.area << '\n';
    for (const auto& item : s.items) {
        out << 'I' << SEPARATOR << s.id << SEPARATOR << item.id << SEPARATOR << item.name << SEPARATOR << item.price
            << SEPARATOR << item.stock << '\n';
    }
}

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

std::string defaultsFingerprint() {
    static const std::string fingerprint = [] {
        std::ostringstream text;
        for (const auto& s : defaultStores()) {
            writeStore(text, s);
        }
        std::uint64_t hash = FNV_OFFSET;
        for (const char c : text.str()) {
            hash ^= static_cast<unsigned char>(c);
            hash *= FNV_PRIME;
        }
        std::ostringstream hex;
        hex << std::hex << std::setw(16) << std::setfill('0') << hash;
        return hex.str();
    }();
    return fingerprint;
}

int StoreCatalog::load(const std::filesystem::path& path) {
    path_ = path;
    common::retire(stores_);  // 畫面可能還拿著舊店家的指標：留到回首頁才釋放
    stores_.clear();
    importedDefaults_ = 0;
    edited_.clear();
    originalPrices_.clear();
    snapshot_ = common::readFile(path).value_or("");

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
    std::string fileFingerprint;  // 舊檔案沒有指紋，保持空白
    int skipped = 0;
    while (const auto line = common::readLine(file)) {
        if (line->empty()) {
            continue;
        }
        const auto f = split(*line);
        const auto id = f.size() > 1 ? common::parseInt(f[1]) : std::nullopt;
        if (f[0] == DEFAULTS_TAG && (f.size() == 2 || f.size() == 3) && id && *id >= 0 && !hasHeader) {
            importedDefaults_ = static_cast<std::size_t>(*id);
            fileFingerprint = f.size() == 3 ? f[2] : "";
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
        // E|店家編號：這家店在後台改過，店家那一行必須先出現
        if (f[0] == "E" && f.size() == EDITED_FIELDS && id && findStore(*id)) {
            edited_.insert(*id);
            continue;
        }
        // D|餐點編號|原價：餐點那一行必須先出現，原價要比現在的價格（特價）高
        if (f[0] == "D" && f.size() == SALE_FIELDS && id) {
            const common::MenuItem* item = findItem(*id);
            const auto original = common::parseInt(f[2]);
            if (item != nullptr && original && *original > item->price && *original <= MAX_PRICE) {
                originalPrices_[*id] = *original;
                continue;
            }
        }
        ++skipped;
    }
    // 有人改了程式裡的預設店家（指紋不同），先把已匯入的預設店家更新成最新版
    const bool defaultsChanged = fileFingerprint != defaultsFingerprint();
    if (defaultsChanged) {
        syncDefaults();
    }
    // 程式裡的預設店家變多了，把新的店家補進檔案；有任何變動（或舊格式的檔案）就存檔，記下新的指紋
    if (addNewDefaults() > 0 || defaultsChanged || !hasHeader) {
        save();
    }
    return skipped;
}

int StoreCatalog::syncDefaults() {
    const auto& defaults = defaultStores();
    int synced = 0;
    for (std::size_t i = 0; i < importedDefaults_ && i < defaults.size(); ++i) {
        const common::Store& latest = defaults[i];
        const auto target = std::find_if(stores_.begin(), stores_.end(),
                                         [&latest](const common::Store& s) { return s.id == latest.id; });
        if (target == stores_.end()) {
            continue;  // 這家店被刪掉了，不補回來
        }
        if (edited_.contains(latest.id)) {
            continue;  // 店家在後台改過，以店家改的為準
        }
        // 新的店名或餐點編號被別家店用掉，就不更新這家，免得資料打架
        bool conflict = false;
        for (const auto& other : stores_) {
            if (other.id == latest.id) {
                continue;
            }
            conflict = conflict || other.name == latest.name;
            for (const auto& item : other.items) {
                conflict = conflict || std::any_of(latest.items.begin(), latest.items.end(),
                                                   [&item](const common::MenuItem& m) { return m.id == item.id; });
            }
        }
        if (!conflict) {
            // 換成預設資料後價格回到預設值，這家店原本的特價紀錄不再成立
            for (const auto& item : target->items) {
                originalPrices_.erase(item.id);
            }
            *target = latest;
            ++synced;
        }
    }
    return synced;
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
    std::ostringstream file;
    file << DEFAULTS_TAG << SEPARATOR << importedDefaults_ << SEPARATOR << defaultsFingerprint() << '\n';
    for (const auto& s : stores_) {
        writeStore(file, s);
        for (const auto& item : s.items) {
            if (const auto sale = originalPrices_.find(item.id); sale != originalPrices_.end()) {
                file << 'D' << SEPARATOR << item.id << SEPARATOR << sale->second << '\n';
            }
        }
        if (edited_.contains(s.id)) {
            file << 'E' << SEPARATOR << s.id << '\n';
        }
    }
    // 先寫暫存檔再整個換掉，前台視窗不會讀到寫一半的檔
    if (!common::writeFileAtomically(path_, file.str())) {
        return false;
    }
    snapshot_ = file.str();
    return true;
}

bool StoreCatalog::reloadLocked() {
    if (path_.empty()) {
        return false;
    }
    const std::optional<std::string> current = common::readFile(path_);
    if (!current || *current == snapshot_) {
        return false;  // 讀不到就保留記憶體資料；沒被改過也不用重讀
    }
    load(path_);
    return true;
}

bool StoreCatalog::refresh() {
    if (path_.empty()) {
        return false;
    }
    const auto lock = common::FileLock::acquire(path_);
    return lock && reloadLocked();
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

std::string editMessage(EditResult result) {
    switch (result) {
        case EditResult::Ok: return ui::t("已更新。", "Updated.");
        case EditResult::NoSuchStore: return ui::t("找不到這家店。", "Store not found.");
        case EditResult::NoSuchItem: return ui::t("找不到這道餐點。", "Item not found.");
        case EditResult::BadName:
            return ui::t("名稱不可空白、不可含「|」，最多 10 個中文字。",
                         "Name can't be blank or contain '|', and must be at most 20 columns wide.");
        case EditResult::BadPrice:
            return ui::t("價格要是 1～" + std::to_string(MAX_PRICE) + " 元。",
                         "Price must be 1 to " + std::to_string(MAX_PRICE) + ".");
        case EditResult::BadStock:
            return ui::t("庫存要是 -1（不限量）、0（售完）或剩下的份數。",
                         "Stock must be -1 (unlimited), 0 (sold out), or the number left.");
        case EditResult::DuplicateName: return ui::t("這家店已經有同名的餐點。", "This store already has an item with that name.");
        case EditResult::Full:
            return ui::t("這家店最多 " + std::to_string(MAX_ITEMS_PER_STORE) + " 道餐點。",
                         "A store can have at most " + std::to_string(MAX_ITEMS_PER_STORE) + " items.");
        case EditResult::BadSalePrice:
            return ui::t("特價要比原價低，至少 1 元。", "Sale price must be at least 1 and below the original price.");
        case EditResult::Busy:
            return ui::t("菜單資料正在被另一個視窗使用，存檔失敗，請再試一次。",
                         "Menu data is in use by another window. Not saved; please try again.");
        case EditResult::OutOfStock:
            return ui::t("有餐點已售完、下架或庫存不足，請調整份數後再試一次。",
                         "Some items are sold out, removed, or low on stock. Adjust the quantity and try again.");
    }
    return "";
}

const common::MenuItem* StoreCatalog::findItem(int itemId) const {
    for (const auto& s : stores_) {
        for (const auto& item : s.items) {
            if (item.id == itemId) {
                return &item;
            }
        }
    }
    return nullptr;
}

common::Store* StoreCatalog::storeOfItem(int itemId, std::size_t& index) {
    for (auto& s : stores_) {
        for (std::size_t i = 0; i < s.items.size(); ++i) {
            if (s.items[i].id == itemId) {
                index = i;
                return &s;
            }
        }
    }
    return nullptr;
}

EditResult StoreCatalog::markEdited(int storeId) {
    edited_.insert(storeId);
    save();  // 存不進去也沒關係，這次執行期間改的內容仍在記憶體裡
    return EditResult::Ok;
}

bool StoreCatalog::isEdited(int storeId) const { return edited_.contains(storeId); }

EditResult StoreCatalog::addItem(int storeId, const std::string& name, int price, int stock) {
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return EditResult::Busy;
    }
    reloadLocked();
    const auto store = std::find_if(stores_.begin(), stores_.end(), [storeId](const common::Store& s) { return s.id == storeId; });
    if (store == stores_.end()) {
        return EditResult::NoSuchStore;
    }
    if (!isValidName(name)) {
        return EditResult::BadName;
    }
    if (price <= 0 || price > MAX_PRICE) {
        return EditResult::BadPrice;
    }
    if (stock < -1) {
        return EditResult::BadStock;
    }
    if (std::any_of(store->items.begin(), store->items.end(), [&name](const common::MenuItem& m) { return m.name == name; })) {
        return EditResult::DuplicateName;
    }
    // 新的序號接在這家店目前最大的序號後面，盡量不重複用刪掉的餐點編號（舊訂單、預約可能還記著它）
    int lastSeq = 0;
    for (const auto& item : store->items) {
        if (item.id / 100 == storeId) {
            lastSeq = std::max(lastSeq, item.id % 100);
        }
    }
    int newId = 0;
    for (int seq = lastSeq + 1; seq <= MAX_ITEMS_PER_STORE && newId == 0; ++seq) {
        if (findItem(storeId * 100 + seq) == nullptr) {
            newId = storeId * 100 + seq;
        }
    }
    if (newId == 0) {
        return EditResult::Full;
    }
    store->items.push_back({newId, name, price, stock});
    return markEdited(storeId);
}

EditResult StoreCatalog::renameItem(int itemId, const std::string& name) {
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return EditResult::Busy;
    }
    reloadLocked();
    std::size_t index = 0;
    common::Store* store = storeOfItem(itemId, index);
    if (store == nullptr) {
        return EditResult::NoSuchItem;
    }
    if (!isValidName(name)) {
        return EditResult::BadName;
    }
    for (std::size_t i = 0; i < store->items.size(); ++i) {
        if (i != index && store->items[i].name == name) {
            return EditResult::DuplicateName;
        }
    }
    store->items[index].name = name;
    return markEdited(store->id);
}

EditResult StoreCatalog::setPrice(int itemId, int price) {
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return EditResult::Busy;
    }
    reloadLocked();
    std::size_t index = 0;
    common::Store* store = storeOfItem(itemId, index);
    if (store == nullptr) {
        return EditResult::NoSuchItem;
    }
    if (price <= 0 || price > MAX_PRICE) {
        return EditResult::BadPrice;
    }
    store->items[index].price = price;
    originalPrices_.erase(itemId);  // 改價格就是取消特價
    return markEdited(store->id);
}

EditResult StoreCatalog::setSalePrice(int itemId, int salePrice) {
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return EditResult::Busy;
    }
    reloadLocked();
    std::size_t index = 0;
    common::Store* store = storeOfItem(itemId, index);
    if (store == nullptr) {
        return EditResult::NoSuchItem;
    }
    common::MenuItem& item = store->items[index];
    const int original = originalPrice(itemId).value_or(item.price);
    if (salePrice <= 0 || salePrice >= original) {
        return EditResult::BadSalePrice;
    }
    originalPrices_[itemId] = original;
    item.price = salePrice;
    return markEdited(store->id);
}

EditResult StoreCatalog::clearSale(int itemId) {
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return EditResult::Busy;
    }
    reloadLocked();
    std::size_t index = 0;
    common::Store* store = storeOfItem(itemId, index);
    if (store == nullptr) {
        return EditResult::NoSuchItem;
    }
    const auto sale = originalPrices_.find(itemId);
    if (sale == originalPrices_.end()) {
        return EditResult::Ok;
    }
    store->items[index].price = sale->second;
    originalPrices_.erase(sale);
    return markEdited(store->id);
}

std::optional<int> StoreCatalog::originalPrice(int itemId) const {
    const auto sale = originalPrices_.find(itemId);
    return sale == originalPrices_.end() ? std::nullopt : std::optional<int>(sale->second);
}

EditResult StoreCatalog::setStock(int itemId, int stock) {
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return EditResult::Busy;
    }
    reloadLocked();
    std::size_t index = 0;
    common::Store* store = storeOfItem(itemId, index);
    if (store == nullptr) {
        return EditResult::NoSuchItem;
    }
    if (stock < -1) {
        return EditResult::BadStock;
    }
    store->items[index].stock = stock;
    return markEdited(store->id);
}

EditResult StoreCatalog::takeStock(const std::vector<std::pair<int, int>>& items) {
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return EditResult::Busy;
    }
    reloadLocked();
    // 先全部檢查過再扣，避免扣到一半才發現某道不夠
    for (const auto& [itemId, quantity] : items) {
        std::size_t index = 0;
        const common::Store* store = storeOfItem(itemId, index);
        if (quantity > 0 && (store == nullptr ||
                             (store->items[index].stock >= 0 && store->items[index].stock < quantity))) {
            return EditResult::OutOfStock;
        }
    }
    for (const auto& [itemId, quantity] : items) {
        std::size_t index = 0;
        common::Store* store = storeOfItem(itemId, index);
        if (store != nullptr && store->items[index].stock >= 0) {
            store->items[index].stock -= quantity;
            edited_.insert(store->id);  // 不記成改過的話，預設店家自動同步會把庫存蓋回去
        }
    }
    save();  // 跟 markEdited 一樣：存不進去時這次執行期間仍以記憶體為準
    return EditResult::Ok;
}

EditResult StoreCatalog::removeItem(int itemId) {
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return EditResult::Busy;
    }
    reloadLocked();
    std::size_t index = 0;
    common::Store* store = storeOfItem(itemId, index);
    if (store == nullptr) {
        return EditResult::NoSuchItem;
    }
    store->items.erase(store->items.begin() + static_cast<std::ptrdiff_t>(index));
    originalPrices_.erase(itemId);
    return markEdited(store->id);
}

std::vector<std::string> lowStockLabels(const common::Store& store) {
    std::vector<std::string> labels;
    std::size_t hidden = 0;
    for (const common::MenuItem& item : store.items) {
        if (item.stock < 0 || item.stock > LOW_STOCK_LIMIT) {
            continue;
        }
        if (labels.size() >= MAX_LOW_STOCK_SHOWN) {
            ++hidden;
            continue;
        }
        labels.push_back(item.name + " " +
                         (item.stock == 0 ? ui::t("售完", "sold out")
                                          : ui::t("剩 ", "") + std::to_string(item.stock) + ui::t("", " left")));
    }
    if (hidden > 0) {
        labels.push_back(ui::t("…等 ", "+") + std::to_string(hidden) + ui::t(" 項", " more"));
    }
    return labels;
}

}  // namespace menu
