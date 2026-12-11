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
    bool save() const;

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
    bool removeRecord(int recordId, int storeId);

private:
    std::filesystem::path path_;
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
