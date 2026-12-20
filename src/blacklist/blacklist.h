#ifndef BLACKLIST_BLACKLIST_H
#define BLACKLIST_BLACKLIST_H

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "ui/widgets.h"

namespace blacklist {

inline const std::filesystem::path DEFAULT_PATH = "data/blacklist.txt";
constexpr int MAX_ALIASES_PER_CUSTOMER = 5;
constexpr std::size_t MAX_BEHAVIOR_BYTES = 120;

enum class AddResult {
    Ok,
    InvalidStudentId,
    InvalidAlias,
    InvalidBehavior,
    InvalidTime,
    InvalidStore,
    AliasLimit,
    AliasExists,
    SaveFailed,
};

struct CustomerAlias {
    int id = 0;
    std::string studentId;
    std::string name;
};

struct BehaviorRecord {
    int id = 0;
    std::string studentId;
    int aliasId = 0;
    int storeId = 0;
    std::string behavior;
    std::string occurredAt;
    std::string createdAt;
};

class BlacklistStore {
public:
    bool load(const std::filesystem::path& path, std::string& error);
    // 原子寫入（先寫 .tmp 再換掉）
    bool save() const;
    // 在鎖內重新讀檔（別家店的後台視窗剛加的紀錄）；搶不到鎖、讀不到或格式錯誤時沿用手上的資料
    void refresh();

    std::vector<CustomerAlias> aliasesOf(const std::string& studentId) const;
    std::vector<BehaviorRecord> recordsOf(const std::string& studentId) const;
    std::vector<BehaviorRecord> recordsOfStore(int storeId) const;
    std::size_t recordCount(const std::string& studentId) const;
    const CustomerAlias* findAlias(int aliasId) const;

    AddResult addAlias(const std::string& studentId, const std::string& name);
    AddResult addRecord(const std::string& studentId, int aliasId, int storeId,
                        const std::string& behavior, const std::string& occurredAt);
    AddResult updateRecord(int recordId, int storeId, int aliasId,
                           const std::string& behavior, const std::string& occurredAt);
    // 新增、修改、刪除都先上鎖、重新讀檔再改；搶不到鎖時回傳 SaveFailed（removeRecord 回傳 false），什麼都沒改
    bool removeRecord(int recordId, int storeId);

private:
    // 呼叫前要先拿到鎖：檔案內容跟上次讀到／寫出的不一樣才重新讀；讀成功才換掉記憶體資料。
    // 檔案有內容卻讀不懂（格式錯誤）時回傳 false，呼叫端不能存檔，否則會用手上不完整的資料蓋掉原檔
    bool reloadLocked();

    std::filesystem::path path_;
    mutable std::string snapshot_;
    int nextAliasId_ = 1;
    int nextRecordId_ = 1;
    std::vector<CustomerAlias> aliases_;
    std::vector<BehaviorRecord> records_;
};

BlacklistStore& store();
std::string maskedNickname(const std::string& nickname);
bool isValidBehavior(const std::string& behavior);
bool isValidAliasName(const std::string& name);
bool validTimestamp(const std::string& value);
void registerBlacklistFeature();
void runBlacklistScreen(ui::Io& io);
void runCustomerRecordScreen(ui::Io& io, const std::string& studentId,
                             const std::string& nickname, const std::string& orderedAt);

}  // namespace blacklist

#endif
