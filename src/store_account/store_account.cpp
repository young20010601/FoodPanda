#include "store_account/store_account.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <system_error>

#include "account/account.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "ui/widgets.h"

namespace store_account {

namespace {

constexpr char SEPARATOR = '|';
constexpr std::size_t FIELD_COUNT = 4;

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream stream(line);
    while (std::getline(stream, field, SEPARATOR)) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == SEPARATOR) {
        fields.emplace_back();
    }
    return fields;
}

bool isHex16(const std::string& text) {
    return text.size() == 16 &&
           std::all_of(text.begin(), text.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}

}  // namespace

std::string normalizeUsername(const std::string& username) {
    std::string normalized = username;
    for (char& c : normalized) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return normalized;
}

bool isValidUsername(const std::string& username) {
    if (username.empty() || username == "0" || username.size() > MAX_USERNAME_LENGTH) {
        return false;
    }
    return std::all_of(username.begin(), username.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
               c == '.';
    });
}

StoreAccountStore::StoreAccountStore(const menu::StoreCatalog& catalog) : catalog_(catalog) {}

bool StoreAccountStore::load(const std::filesystem::path& path, int& skippedRows, std::string& error) {
    path_ = path;
    accounts_.clear();
    skippedRows = 0;
    error.clear();

    std::error_code ec;
    const bool exists = std::filesystem::exists(path_, ec);
    if (ec) {
        error = "無法檢查帳號資料檔：" + path_.string();
        return false;
    }
    if (!exists) {
        if (path_.has_parent_path()) {
            std::filesystem::create_directories(path_.parent_path(), ec);
            if (ec) {
                error = "無法建立帳號資料目錄：" + path_.parent_path().string();
                return false;
            }
        }
        if (!common::writeFileAtomically(path_, "")) {
            error = "無法建立帳號資料檔：" + path_.string();
            return false;
        }
        snapshot_.clear();
        return true;
    }

    // 快照要在解析之前讀：檔案剛好被另一個視窗換掉時，快照只會比解析的資料舊，不會比較新而漏讀
    const std::string snapshot = common::readFile(path_).value_or("");
    std::ifstream file(path_);
    if (!file) {
        error = "無法讀取帳號資料檔：" + path_.string();
        return false;
    }

    while (const auto line = common::readLine(file)) {
        if (line->empty()) {
            continue;
        }
        const auto fields = split(*line);
        std::optional<int> storeId;
        if (fields.size() == FIELD_COUNT) {
            storeId = common::parseInt(fields[0]);
        }
        if (!storeId || *storeId <= 0 || !isValidUsername(fields[1]) || !isHex16(fields[2]) || !isHex16(fields[3]) ||
            catalog_.findStore(*storeId) == nullptr || hasAccountForStore(*storeId)) {
            ++skippedRows;
            continue;
        }
        const std::string username = normalizeUsername(fields[1]);
        const bool duplicateUsername =
            std::any_of(accounts_.begin(), accounts_.end(),
                        [&username](const Account& account) { return account.username == username; });
        if (duplicateUsername) {
            ++skippedRows;
            continue;
        }
        accounts_.push_back({*storeId, username, fields[2], fields[3]});
    }
    if (file.bad()) {
        accounts_.clear();
        error = "讀取帳號資料檔時發生錯誤：" + path_.string();
        return false;
    }
    snapshot_ = snapshot;
    return true;
}

void StoreAccountStore::reloadLocked() {
    const std::optional<std::string> current = common::readFile(path_);
    if (path_.empty() || !current || *current == snapshot_) {
        return;
    }
    StoreAccountStore fresh(catalog_);
    int skippedRows = 0;
    std::string error;
    if (fresh.load(path_, skippedRows, error)) {
        accounts_ = std::move(fresh.accounts_);
        snapshot_ = std::move(fresh.snapshot_);
    }
}

void StoreAccountStore::refresh() {
    if (path_.empty()) {
        return;
    }
    if (const auto lock = common::FileLock::acquire(path_)) {
        reloadLocked();
    }
}

bool StoreAccountStore::save() const {
    if (path_.empty()) {
        return false;
    }
    std::error_code ec;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
        if (ec) {
            return false;
        }
    }
    std::ostringstream file;
    for (const Account& account : accounts_) {
        file << account.storeId << SEPARATOR << account.username << SEPARATOR << account.salt << SEPARATOR
             << account.passwordHash << '\n';
    }
    if (!common::writeFileAtomically(path_, file.str())) {
        return false;
    }
    snapshot_ = file.str();
    return true;
}

Result StoreAccountStore::createAccount(int storeId, const std::string& username, const std::string& password) {
    if (catalog_.findStore(storeId) == nullptr) {
        return Result::NoSuchStore;
    }
    // 兩個後台視窗同時認領：上鎖後重新讀檔，同一家店、同一個帳號名稱不會被建立兩次
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return Result::SaveFailed;
    }
    reloadLocked();
    if (hasAccountForStore(storeId)) {
        return Result::StoreAlreadyClaimed;
    }
    if (!isValidUsername(username)) {
        return Result::InvalidUsername;
    }
    const std::string normalizedUsername = normalizeUsername(username);
    if (std::any_of(accounts_.begin(), accounts_.end(), [&normalizedUsername](const Account& account) {
            return account.username == normalizedUsername;
        })) {
        return Result::DuplicateUsername;
    }
    if (!account::isValidPassword(password)) {
        return Result::InvalidPassword;
    }

    const std::string salt = account::makeSalt();
    accounts_.push_back({storeId, normalizedUsername, salt, account::hashPassword(password, salt)});
    if (!save()) {
        accounts_.pop_back();
        return Result::SaveFailed;
    }
    return Result::Ok;
}

std::string defaultUsername(int storeId) { return "store" + std::to_string(storeId); }

std::string defaultPassword(int storeId) {
    // 用固定的鹽算雜湊再取前 8 碼：每次執行都一樣，但從帳號猜不出來
    return account::hashPassword(defaultUsername(storeId), "foodpanda-default-store").substr(0, 8);
}

int StoreAccountStore::addDefaultAccounts() {
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return -1;
    }
    reloadLocked();
    const std::vector<Account> before = accounts_;
    for (const common::Store* store : unclaimedStores()) {
        const std::string username = defaultUsername(store->id);
        if (hasUsername(username)) {
            continue;  // 這個帳號名稱已經被別家店用掉了，這家店留著沒有帳號
        }
        const std::string salt = account::makeSalt();
        accounts_.push_back({store->id, username, salt, account::hashPassword(defaultPassword(store->id), salt)});
    }
    const int added = static_cast<int>(accounts_.size() - before.size());
    if (added > 0 && !save()) {
        accounts_ = before;
        return -1;
    }
    return added;
}

bool StoreAccountStore::hasUsername(const std::string& username) const {
    if (!isValidUsername(username)) {
        return false;
    }
    const std::string normalizedUsername = normalizeUsername(username);
    return std::any_of(accounts_.begin(), accounts_.end(), [&normalizedUsername](const Account& account) {
        return account.username == normalizedUsername;
    });
}

std::optional<int> StoreAccountStore::login(const std::string& username, const std::string& password) const {
    if (!isValidUsername(username) || !account::isValidPassword(password)) {
        return std::nullopt;
    }
    const std::string normalizedUsername = normalizeUsername(username);
    const auto account = std::find_if(accounts_.begin(), accounts_.end(), [&normalizedUsername](const Account& item) {
        return item.username == normalizedUsername;
    });
    if (account == accounts_.end() || account::hashPassword(password, account->salt) != account->passwordHash) {
        return std::nullopt;
    }
    return account->storeId;
}

bool StoreAccountStore::hasAccountForStore(int storeId) const {
    return std::any_of(accounts_.begin(), accounts_.end(),
                       [storeId](const Account& account) { return account.storeId == storeId; });
}

std::vector<const common::Store*> StoreAccountStore::unclaimedStores() const {
    std::vector<const common::Store*> stores;
    for (const common::Store& store : catalog_.stores()) {
        if (!hasAccountForStore(store.id)) {
            stores.push_back(&store);
        }
    }
    return stores;
}

std::string resultMessage(Result result) {
    switch (result) {
        case Result::Ok: return ui::t("帳號已建立。", "Account created.");
        case Result::NoSuchStore: return ui::t("找不到這家店。", "Store not found.");
        case Result::StoreAlreadyClaimed: return ui::t("這家店已經設定帳號。", "This store already has an account.");
        case Result::InvalidUsername:
            return ui::t("帳號限 1～32 個英數字、底線、連字號或句點。",
                         "Username must be 1–32 letters, digits, underscores, hyphens, or periods.");
        case Result::DuplicateUsername: return ui::t("這個帳號已被使用。", "That username is already taken.");
        case Result::InvalidPassword:
            return ui::t("密碼須為 6～32 個可見 ASCII 字元，且不能有空白。",
                         "Password must be 6–32 visible ASCII characters with no spaces.");
        case Result::SaveFailed: return ui::t("帳號無法儲存，請檢查資料檔。", "Could not save the account data.");
    }
    return ui::t("未知錯誤。", "Unknown error.");
}

}  // namespace store_account
