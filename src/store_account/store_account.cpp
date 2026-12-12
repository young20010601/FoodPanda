#include "store_account/store_account.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <system_error>

#include "account/account.h"
#include "common/input.h"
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
        std::ofstream created(path_);
        if (!created) {
            error = "無法建立帳號資料檔：" + path_.string();
            return false;
        }
        return true;
    }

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
    return true;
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
    std::filesystem::path temporaryPath = path_;
    temporaryPath += ".tmp";
    std::ofstream file(temporaryPath);
    if (!file) {
        return false;
    }
    for (const Account& account : accounts_) {
        file << account.storeId << SEPARATOR << account.username << SEPARATOR << account.salt << SEPARATOR
             << account.passwordHash << '\n';
    }
    file.flush();
    if (!file) {
        file.close();
        std::filesystem::remove(temporaryPath, ec);
        return false;
    }
    file.close();
    if (!file) {
        std::filesystem::remove(temporaryPath, ec);
        return false;
    }

    std::filesystem::rename(temporaryPath, path_, ec);
    if (ec) {
        std::filesystem::remove(temporaryPath, ec);
        return false;
    }
    return true;
}

Result StoreAccountStore::createAccount(int storeId, const std::string& username, const std::string& password) {
    if (catalog_.findStore(storeId) == nullptr) {
        return Result::NoSuchStore;
    }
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
