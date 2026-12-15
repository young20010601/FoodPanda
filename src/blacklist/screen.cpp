#include "blacklist/screen.h"

#include "blacklist/blacklist.h"

#include "account/account.h"
#include "common/input.h"
#include "store_account/screen.h"
#include "ui/features.h"
#include "ui/widgets.h"

namespace blacklist {

namespace {

std::string addResultText(AddResult result) {
    switch (result) {
        case AddResult::Ok: return "紀錄已保存。";
        case AddResult::InvalidStudentId: return "顧客帳戶資料無效。";
        case AddResult::InvalidAlias: return "奧客名無效。";
        case AddResult::InvalidBehavior: return "奧客行為不可空白、最多 120 位元且不得含分隔符。";
        case AddResult::InvalidTime: return "時間格式要是 YYYY-MM-DD HH:MM。";
        case AddResult::InvalidStore: return "店家身分無效。";
        case AddResult::AliasLimit: return "同一顧客最多只能有 5 個奧客名。";
        case AddResult::AliasExists: return "這個奧客名已存在，請沿用既有名稱。";
        case AddResult::SaveFailed: return "無法保存奧客紀錄。";
    }
    return "";
}

std::optional<std::string> askText(ui::Io& io, const std::string& prompt) {
    io.out << prompt;
    return common::readLine(io.in);
}

void addRecord(ui::Io& io, const std::string& studentId, const std::string& orderedAt,
               std::string& notice) {
    const auto storeId = store_account::currentStoreId();
    if (!storeId) {
        notice = "請先登入店家後台。";
        return;
    }

    BlacklistStore& records = store();
    std::vector<CustomerAlias> aliases = records.aliasesOf(studentId);
    int aliasId = 0;
    if (aliases.empty()) {
        const auto name = askText(io, "輸入奧客名（輸入 0 取消）> ");
        if (!name || *name == "0") return;
        const AddResult aliasResult = records.addAlias(studentId, *name);
        if (aliasResult != AddResult::Ok) {
            notice = addResultText(aliasResult);
            return;
        }
        aliases = records.aliasesOf(studentId);
        aliasId = aliases.back().id;
    } else {
        io.out << "請選擇奧客名，輸入 0 新增：\n";
        for (std::size_t i = 0; i < aliases.size(); ++i) {
            io.out << i + 1 << ". " << aliases[i].name << '\n';
        }
        const auto choice = common::readInt("奧客名：", 0, static_cast<int>(aliases.size()));
        if (!choice) return;
        if (*choice == 0) {
            const auto name = askText(io, "新增奧客名（輸入 0 取消）> ");
            if (!name || *name == "0") return;
            const AddResult aliasResult = records.addAlias(studentId, *name);
            if (aliasResult != AddResult::Ok) {
                notice = addResultText(aliasResult);
                return;
            }
            aliases = records.aliasesOf(studentId);
            aliasId = aliases.back().id;
        } else {
            aliasId = aliases[static_cast<std::size_t>(*choice - 1)].id;
        }
    }

    const auto behavior = askText(io, "奧客行為（最多 120 位元，輸入 0 取消）> ");
    if (!behavior || *behavior == "0") return;
    const auto occurred = askText(io, "發生時間（預設 " + orderedAt + "，直接 Enter 使用；0 取消）> ");
    if (!occurred) return;
    if (*occurred == "0") return;
    const std::string occurredAt = occurred->empty() ? orderedAt : *occurred;
    notice = addResultText(records.addRecord(studentId, aliasId, *storeId, *behavior, occurredAt));
}

void deleteRecord(ui::Io& io, BlacklistStore& records,
                  const BehaviorRecord& record, std::string& notice) {
    const auto storeId = store_account::currentStoreId();
    if (!storeId) {
        notice = "請先登入店家後台。";
        return;
    }
    io.out << "確定刪除這筆紀錄？輸入 1 確認，其他取消：";
    const auto line = common::readLine(io.in);
    if (line && *line == "1") {
        notice = records.removeRecord(record.id, *storeId)
                     ? "奧客紀錄已刪除。"
                     : "只能刪除本店建立的紀錄。";
    }
}

void editRecord(ui::Io& io, BlacklistStore& records,
                const BehaviorRecord& record, std::string& notice) {
    const auto storeId = store_account::currentStoreId();
    if (!storeId || record.storeId != *storeId) {
        notice = "只能修改本店建立的紀錄。";
        return;
    }

    const std::vector<CustomerAlias> aliases = records.aliasesOf(record.studentId);
    int aliasId = record.aliasId;
    if (!aliases.empty()) {
        io.out << "請選擇奧客名：\n";
        for (std::size_t i = 0; i < aliases.size(); ++i) {
            io.out << i + 1 << ". " << aliases[i].name << '\n';
        }
        const auto choice = common::readInt("奧客名：", 1, static_cast<int>(aliases.size()));
        if (!choice) return;
        aliasId = aliases[static_cast<std::size_t>(*choice - 1)].id;
    }

    const auto behavior = askText(io, "新奧客行為（輸入 0 取消）> ");
    if (!behavior || *behavior == "0") return;
    const auto occurred = askText(io, "新發生時間（" + record.occurredAt +
                                    "，直接 Enter 維持；輸入 0 取消）> ");
    if (!occurred || *occurred == "0") return;
    const std::string occurredAt = occurred->empty() ? record.occurredAt : *occurred;
    const AddResult result = records.updateRecord(
        record.id, *storeId, aliasId, *behavior, occurredAt);
    notice = addResultText(result);
}

}  // namespace

void runCustomerRecordScreen(ui::Io& io, const std::string& studentId,
                             const std::string&, const std::string& orderedAt) {
    store().refresh();  // 進入時重新讀檔：別家店剛加的紀錄也看得到
    std::string notice;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        const std::optional<common::User> customer =
            account::findUser(account::DEFAULT_PATH, studentId);
        const std::string customerName = customer ? customer->nickname : "顧客";
        ui::Block content = {
            ui::paint("顧客：" + customerName, ui::color::BOLD),
        };
        if (!notice.empty()) {
            content.push_back(notice);
        }
        BlacklistStore& records = store();
        const std::vector<CustomerAlias> aliases = records.aliasesOf(studentId);
        const std::vector<BehaviorRecord> behaviors = records.recordsOf(studentId);
        content.push_back("奧客名：" + (aliases.empty() ? "尚無" : aliases.front().name));
        if (behaviors.empty()) {
            content.push_back("目前沒有奧客行為紀錄。");
        } else {
            for (const auto& record : behaviors) {
                const CustomerAlias* alias = records.findAlias(record.aliasId);
                const std::string aliasName = alias == nullptr ? "未命名" : alias->name;
                content.push_back(aliasName + "｜" + record.occurredAt + "｜" + record.behavior);
                if (const auto storeId = store_account::currentStoreId();
                    storeId && record.storeId == *storeId) {
                    content.push_back(keys.add([&records, record, &notice](ui::Io& actionIo) {
                        editRecord(actionIo, records, record, notice);
                    }) + " 修改本店此筆紀錄");
                    content.push_back(keys.add([&records, record, &notice](ui::Io& actionIo) {
                        deleteRecord(actionIo, records, record, notice);
                    }) + " 刪除本店此筆紀錄");
                }
            }
        }
        content.push_back(keys.add([&](ui::Io& actionIo) {
            addRecord(actionIo, studentId, orderedAt, notice);
        }) + " 新增奧客紀錄");
        return content;
    });
}

void runBlacklistScreen(ui::Io& io) {
    store().refresh();
    const auto storeId = store_account::currentStoreId();
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        if (!storeId) {
            return ui::Block{"請先登入店家後台。"};
        }
        ui::Block content = {ui::paint("奧客紀錄", ui::color::BOLD)};
        const std::vector<BehaviorRecord> records = store().recordsOfStore(*storeId);
        if (records.empty()) {
            content.push_back("目前沒有本店建立的奧客紀錄。");
            return content;
        }
        for (const BehaviorRecord& record : records) {
            const CustomerAlias* alias = store().findAlias(record.aliasId);
            const std::string aliasName = alias == nullptr ? "未命名" : alias->name;
            const std::optional<common::User> customer =
                account::findUser(account::DEFAULT_PATH, record.studentId);
            const std::string customerName = customer ? customer->nickname : "顧客";
            content.push_back(keys.add([studentId = record.studentId,
                                        customerName,
                                        orderedAt = record.occurredAt](ui::Io& actionIo) {
                                  runCustomerRecordScreen(actionIo, studentId, customerName, orderedAt);
                              }) +
                              " " + customerName + "｜" + aliasName + "｜" +
                              record.occurredAt + "｜" + record.behavior);
        }
        return content;
    });
}

void registerBlacklistFeature() {
    ui::registerFeature(ui::Feature::Blacklist, [](ui::Io& io) {
        runBlacklistScreen(io);
    });
}

}  // namespace blacklist
