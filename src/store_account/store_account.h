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

// 預設帳號：程式替每家還沒有帳號的店家建立一組，帳號是「store＋店家編號」（例如 store1），
// 密碼是由店家編號算出的 8 碼英數字（Demo 用，帳密表見 README）。不開放自行認領店家，避免顧客冒充店家
std::string defaultUsername(int storeId);
std::string defaultPassword(int storeId);

class StoreAccountStore {
public:
    explicit StoreAccountStore(const menu::StoreCatalog& catalog);

    // 讀取帳號資料；檔案不存在時建立空檔。格式錯誤的行會略過並計入 skippedRows。
    bool load(const std::filesystem::path& path, int& skippedRows, std::string& error);
    // 原子寫入（先寫 .tmp 再換掉），另一個視窗不會讀到寫一半的檔
    bool save() const;
    // 在鎖內重新讀檔（另一個後台視窗剛建立的帳號）；搶不到鎖、讀不到或讀檔出錯時沿用手上的資料。登入前呼叫
    void refresh();

    // 先上鎖、重新讀檔，再檢查店家有沒有被認領、帳號名稱有沒有重複；搶不到鎖回傳 SaveFailed
    Result createAccount(int storeId, const std::string& username, const std::string& password);
    // 上鎖、重新讀檔後，替還沒有帳號的店家建立預設帳號並存檔；回傳建立幾個，搶不到鎖或存檔失敗回傳 -1
    int addDefaultAccounts();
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

    // 呼叫前要先拿到鎖：檔案內容跟上次讀到／寫出的不一樣才重新讀；讀進另一份，成功才換掉帳號清單
    void reloadLocked();

    const menu::StoreCatalog& catalog_;
    std::filesystem::path path_;
    std::vector<Account> accounts_;
    mutable std::string snapshot_;
};

}  // namespace store_account

#endif
