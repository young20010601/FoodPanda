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
        case AddResult::Ok: return ui::t("紀錄已保存。", "Record saved.");
        case AddResult::InvalidStudentId: return ui::t("顧客帳戶資料無效。", "Invalid customer account.");
        case AddResult::InvalidAlias: return ui::t("奧客名無效。", "Invalid alias.");
        case AddResult::InvalidBehavior: return ui::t("奧客行為不可空白、最多 120 位元且不得含分隔符。", "Behavior must not be blank, at most 120 bytes, and no separators.");
        case AddResult::InvalidTime: return ui::t("時間格式要是 YYYY-MM-DD HH:MM。", "Time must be YYYY-MM-DD HH:MM.");
        case AddResult::InvalidStore: return ui::t("店家身分無效。", "Invalid store.");
        case AddResult::AliasLimit: return ui::t("同一顧客最多只能有 5 個奧客名。", "A customer can have at most 5 aliases.");
        case AddResult::AliasExists: return ui::t("這個奧客名已存在，請沿用既有名稱。", "This alias already exists; please reuse it.");
        case AddResult::SaveFailed: return ui::t("無法保存奧客紀錄。", "Could not save the record.");
    }
    return "";
}

std::optional<std::string> askText(ui::Io& io, const std::string& prompt) { return ui::readLine(io, prompt); }

void addRecord(ui::Io& io, const std::string& studentId, const std::string& orderedAt,
               std::string& notice) {
    const auto storeId = store_account::currentStoreId();
    if (!storeId) {
        notice = ui::t("請先登入店家後台。", "Please log in to the store dashboard first.");
        return;
    }

    BlacklistStore& records = store();
    const std::vector<CustomerAlias> aliases = records.aliasesOf(studentId);
    // 全部問完才存：中途取消（0、輸入結束或 ~ 回首頁）不會只留下新的奧客名
    int aliasId = 0;
    std::optional<std::string> newAlias;
    if (aliases.empty()) {
        newAlias = askText(io, ui::t("輸入奧客名（輸入 0 取消）> ", "Alias (0 to cancel) > "));
        if (!newAlias || *newAlias == "0") return;
    } else {
        io.out << ui::t("請選擇奧客名，輸入 0 新增：", "Choose an alias, or 0 to add one:") << '\n';
        for (std::size_t i = 0; i < aliases.size(); ++i) {
            io.out << i + 1 << ". " << aliases[i].name << '\n';
        }
        const auto choice = ui::readInt(io, ui::t("奧客名：", "Alias: "), 0, static_cast<int>(aliases.size()));
        if (!choice) return;
        if (*choice == 0) {
            newAlias = askText(io, ui::t("新增奧客名（輸入 0 取消）> ", "New alias (0 to cancel) > "));
            if (!newAlias || *newAlias == "0") return;
        } else {
            aliasId = aliases[static_cast<std::size_t>(*choice - 1)].id;
        }
    }

    const auto behavior = askText(io, ui::t("奧客行為（最多 120 位元，輸入 0 取消）> ", "Behavior (up to 120 bytes, 0 to cancel) > "));
    if (!behavior || *behavior == "0") return;
    const auto occurred = askText(io, ui::t("發生時間（預設 " + orderedAt + "，直接 Enter 使用；0 取消）> ", "Time (default " + orderedAt + ", Enter to use it; 0 to cancel) > "));
    if (!occurred) return;
    if (*occurred == "0") return;
    const std::string occurredAt = occurred->empty() ? orderedAt : *occurred;
    if (newAlias) {
        const AddResult aliasResult = records.addAlias(studentId, *newAlias);
        if (aliasResult != AddResult::Ok) {
            notice = addResultText(aliasResult);
            return;
        }
        aliasId = records.aliasesOf(studentId).back().id;
    }
    notice = addResultText(records.addRecord(studentId, aliasId, *storeId, *behavior, occurredAt));
}

void deleteRecord(ui::Io& io, BlacklistStore& records,
                  const BehaviorRecord& record, std::string& notice) {
    const auto storeId = store_account::currentStoreId();
    if (!storeId) {
        notice = ui::t("請先登入店家後台。", "Please log in to the store dashboard first.");
        return;
    }
    const auto line = ui::readLine(io, ui::t("確定刪除這筆紀錄？輸入 1 確認，其他取消：", "Delete this record? Enter 1 to confirm, anything else cancels: "));
    if (line && *line == "1") {
        notice = records.removeRecord(record.id, *storeId)
                     ? ui::t("奧客紀錄已刪除。", "Record deleted.")
                     : ui::t("只能刪除本店建立的紀錄。", "You can only delete records created by your store.");
    }
}

void editRecord(ui::Io& io, BlacklistStore& records,
                const BehaviorRecord& record, std::string& notice) {
    const auto storeId = store_account::currentStoreId();
    if (!storeId || record.storeId != *storeId) {
        notice = ui::t("只能修改本店建立的紀錄。", "You can only edit records created by your store.");
        return;
    }

    const std::vector<CustomerAlias> aliases = records.aliasesOf(record.studentId);
    int aliasId = record.aliasId;
    if (!aliases.empty()) {
        io.out << ui::t("請選擇奧客名：", "Choose an alias:") << '\n';
        for (std::size_t i = 0; i < aliases.size(); ++i) {
            io.out << i + 1 << ". " << aliases[i].name << '\n';
        }
        const auto choice = ui::readInt(io, ui::t("奧客名：", "Alias: "), 1, static_cast<int>(aliases.size()));
        if (!choice) return;
        aliasId = aliases[static_cast<std::size_t>(*choice - 1)].id;
    }

    const auto behavior = askText(io, ui::t("新奧客行為（輸入 0 取消）> ", "New behavior (0 to cancel) > "));
    if (!behavior || *behavior == "0") return;
    const auto occurred = askText(io, ui::t("新發生時間（" + record.occurredAt + "，直接 Enter 維持；輸入 0 取消）> ",
                                          "New time (" + record.occurredAt + ", Enter to keep; 0 to cancel) > "));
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
        const std::string customerName = customer ? customer->nickname : ui::t("顧客", "Customer");
        ui::Block content = {
            ui::paint(ui::t("顧客：", "Customer: ") + customerName, ui::color::BOLD),
        };
        if (!notice.empty()) {
            content.push_back(notice);
        }
        BlacklistStore& records = store();
        const std::vector<CustomerAlias> aliases = records.aliasesOf(studentId);
        const std::vector<BehaviorRecord> behaviors = records.recordsOf(studentId);
        content.push_back(ui::t("奧客名：", "Alias: ") + (aliases.empty() ? ui::t("尚無", "None") : aliases.front().name));
        if (behaviors.empty()) {
            content.push_back(ui::t("目前沒有奧客行為紀錄。", "No behavior records yet."));
        } else {
            for (const auto& record : behaviors) {
                const CustomerAlias* alias = records.findAlias(record.aliasId);
                const std::string aliasName = alias == nullptr ? ui::t("未命名", "Unnamed") : alias->name;
                content.push_back(aliasName + "｜" + record.occurredAt + "｜" + record.behavior);
                if (const auto storeId = store_account::currentStoreId();
                    storeId && record.storeId == *storeId) {
                    content.push_back(keys.add([&records, record, &notice](ui::Io& actionIo) {
                        editRecord(actionIo, records, record, notice);
                    }) + " " + ui::t("修改本店此筆紀錄", "Edit this record"));
                    content.push_back(keys.add([&records, record, &notice](ui::Io& actionIo) {
                        deleteRecord(actionIo, records, record, notice);
                    }) + " " + ui::t("刪除本店此筆紀錄", "Delete this record"));
                }
            }
        }
        content.push_back(keys.add([&](ui::Io& actionIo) {
            addRecord(actionIo, studentId, orderedAt, notice);
        }) + " " + ui::t("新增奧客紀錄", "Add a record"));
        return content;
    });
}

void runBlacklistScreen(ui::Io& io) {
    store().refresh();
    const auto storeId = store_account::currentStoreId();
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        if (!storeId) {
            return ui::Block{ui::t("請先登入店家後台。", "Please log in to the store dashboard first.")};
        }
        ui::Block content = {ui::paint(ui::t("奧客紀錄", "Problem-customer records"), ui::color::BOLD)};
        const std::vector<BehaviorRecord> records = store().recordsOfStore(*storeId);
        if (records.empty()) {
            content.push_back(ui::t("目前沒有本店建立的奧客紀錄。", "Your store has no problem-customer records yet."));
            return content;
        }
        for (const BehaviorRecord& record : records) {
            const CustomerAlias* alias = store().findAlias(record.aliasId);
            const std::string aliasName = alias == nullptr ? ui::t("未命名", "Unnamed") : alias->name;
            const std::optional<common::User> customer =
                account::findUser(account::DEFAULT_PATH, record.studentId);
            const std::string customerName = customer ? customer->nickname : ui::t("顧客", "Customer");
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
    // 直接按 Enter 重新整理、畫首頁前重新讀奧客紀錄（畫面每次重畫都複製一份資料，不拿舊指標）
    ui::addDataRefresher([] { store().refresh(); });
    ui::registerFeature(ui::Feature::Blacklist, [](ui::Io& io) {
        runBlacklistScreen(io);
    });
}

}  // namespace blacklist
