#ifndef STORE_ACCOUNT_STORE_ACCOUNT_H
#define STORE_ACCOUNT_STORE_ACCOUNT_H

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "common/store.h"
#include "menu/menu.h"

namespace store_account {

inline const std::filesystem::path DEFAULT_PATH = "data/store_accounts.txt";

constexpr std::size_t MAX_USERNAME_LENGTH = 32;

enum class Result {
    Ok,
    NoSuchStore,
    StoreAlreadyClaimed,
    InvalidUsername,
    DuplicateUsername,
    InvalidPassword,
    SaveFailed,
};

std::string normalizeUsername(const std::string& username);
bool isValidUsername(const std::string& username);
std::string resultMessage(Result result);

class StoreAccountStore {
public:
    explicit StoreAccountStore(const menu::StoreCatalog& catalog);

    // 讀取帳號資料；檔案不存在時建立空檔。格式錯誤的行會略過並計入 skippedRows。
    bool load(const std::filesystem::path& path, int& skippedRows, std::string& error);
    bool save() const;

    Result createAccount(int storeId, const std::string& username, const std::string& password);
    bool hasUsername(const std::string& username) const;
    std::optional<int> login(const std::string& username, const std::string& password) const;
    bool hasAccountForStore(int storeId) const;
    std::vector<const common::Store*> unclaimedStores() const;
    std::size_t size() const { return accounts_.size(); }

private:
    struct Account {
        int storeId;
        std::string username;
        std::string salt;
        std::string passwordHash;
    };

    const menu::StoreCatalog& catalog_;
    std::filesystem::path path_;
    std::vector<Account> accounts_;
};

}  // namespace store_account

#endif
