#include "order_history/order_history.h"

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <system_error>
#include <utility>

#include "common/input.h"
#include "complaint/complaint.h"
#include "customer_orders/customer_orders.h"
#include "blacklist/screen.h"
#include "blacklist/blacklist.h"
#include "account/account.h"
#include "order_notes/order_notes.h"
#include "order_notes/screen.h"
#include "pickup/pickup.h"
#include "store_account/screen.h"
#include "ui/features.h"

namespace order_history {

namespace {

std::string statusLabel(OrderStatus status) {
    switch (status) {
        case OrderStatus::Pending: return ui::t("待處理", "Pending");
        case OrderStatus::Preparing: return ui::t("製作中", "Preparing");
        case OrderStatus::Delivering: return ui::t("配送中", "Delivering");
        case OrderStatus::Completed: return ui::t("已完成", "Completed");
        case OrderStatus::Cancelled: return ui::t("已取消", "Cancelled");
        case OrderStatus::Refunded: return ui::t("已退款", "Refunded");
    }
    return "";
}

std::vector<std::string> splitCustomerFields(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream input(line);
    while (std::getline(input, field, '|')) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == '|') {
        fields.emplace_back();
    }
    return fields;
}

std::string money(int amount) {
    std::string digits = std::to_string(amount);
    for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) {
        digits.insert(static_cast<std::size_t>(i), ",");
    }
    return "$" + digits;
}

void showOrderDetails(ui::Io& io, OrderRecord order, int storeId) {
    std::string notice;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        const std::vector<blacklist::BehaviorRecord> records =
            blacklist::store().recordsOf(order.studentId);
        std::string aliasSummary = "尚無";
        for (const auto& record : records) {
            if (const blacklist::CustomerAlias* alias = blacklist::store().findAlias(record.aliasId)) {
                if (aliasSummary == "尚無") {
                    aliasSummary = alias->name;
                } else if (aliasSummary.find(alias->name) == std::string::npos) {
                    aliasSummary += "、" + alias->name;
                }
            }
        }
        ui::Block lines = {
            ui::t("顧客：", "Customer: ") + order.nickname,
            ui::t("奧客名：", "Blacklist names: ") + aliasSummary,
            ui::t("奧客紀錄：", "Blacklist records: ") +
                std::to_string(records.size()) + ui::t(" 筆", " records"),
            ui::t("外送員：", "Courier: ") + order.courier,
            ui::t("餐點：", "Items: ") + order.items,
        };
        // 顧客備註：長備註切成好幾行（續行對齊在「備註：」後面），框不會被撐寬
        if (order.note.empty()) {
            lines.push_back(ui::t("備註：", "Note: ") + ui::paint(ui::t("（無備註）", "(none)"), ui::color::GRAY));
        } else {
            const std::size_t noteWidth = ui::screenWidth() > 16 ? ui::screenWidth() - 16 : 1;
            const ui::Block noteLines = order_notes::wrapNote(order.note, noteWidth);
            for (std::size_t i = 0; i < noteLines.size(); ++i) {
                lines.push_back((i == 0 ? ui::t("備註：", "Note: ") : std::string(6, ' ')) + noteLines[i]);
            }
        }
        lines.insert(lines.end(), {
            ui::t("訂餐時間：", "Ordered at: ") + order.orderedAt,
            ui::t("狀態：", "Status: ") + statusLabel(order.status),
            ui::t("總金額：", "Total: ") + money(order.totalPrice) +
                (order.refunded > 0
                     ? "  " + ui::paint(ui::t("已退款 ", "Refunded ") + money(order.refunded), ui::color::RED)
                     : ""),
            keys.add([order](ui::Io& actionIo) {
                blacklist::runCustomerRecordScreen(
                    actionIo, order.studentId, order.nickname, order.orderedAt);
            }) + " " + ui::t("查看／新增奧客紀錄", "View/add blacklist record"),
        });
        // 外送中的單由店家標記送達，顧客沒按「確認收餐」訂單也會結束
        if (order.status == OrderStatus::Delivering) {
            lines.push_back(keys.add([&order, &notice, storeId](ui::Io&) {
                const std::optional<int> storeOrderId = common::parseInt(order.id.substr(1));
                std::string error;
                if (storeOrderId && customer_orders::orders().markDeliveredByStore(*storeOrderId, storeId, error)) {
                    order.status = OrderStatus::Completed;
                    notice = ui::t("已標記送達，訂單完成。", "Marked as delivered. Order completed.");
                    if (const auto* store = customer_orders::orders().findStoreOrder(*storeOrderId)) {
                        pickup::notify(order.studentId, store->storeName, "餐點已送達，訂單完成");
                    }
                } else {
                    notice = error.empty() ? ui::t("找不到這筆訂單。", "Order not found.") : error;
                }
            }) + " " + ui::t("標記已送達", "Mark as delivered"));
        }
        if (!notice.empty()) {
            lines.push_back(ui::paint(notice, order.status == OrderStatus::Completed ? ui::color::GREEN : ui::color::RED));
        }
        std::size_t width = ui::screenWidth();  // 跟畫面一樣寬，內容更寬時再加寬
        for (const auto& line : lines) {
            width = std::max(width, ui::displayWidth(line) + 4);
        }
        return ui::box(lines, width, ui::color::LINE,
                       ui::t("訂單詳情｜店家訂單 ", "Order details | store order ") + order.id);
    });
}

void showHistory(ui::Io& io, const std::filesystem::path& path, int storeId, std::vector<OrderRecord> orders) {
    constexpr std::size_t PAGE_SIZE = 5;
    std::size_t page = 0;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        // 每次重畫都重新讀檔（直接按 Enter 就看得到新訂單）；讀失敗時沿用手上的資料
        std::vector<OrderRecord> fresh;
        std::string error;
        if (loadOrders(path, storeId, fresh, error)) {
            orders = std::move(fresh);
        }
        ui::Block screen = {
            ui::paint(ui::t("訂單歷史紀錄", "Order history"), ui::color::BOLD),
            ui::paint(ui::t("顧客付款訂單（只顯示目前登入店家的逐店紀錄）",
                            "Customer payment orders (current store only)."),
                      ui::color::GRAY),
        };
        if (orders.empty()) {
            screen.push_back(ui::t("目前沒有訂單紀錄。", "There are no order records."));
            return screen;
        }

        const std::size_t pageCount = (orders.size() + PAGE_SIZE - 1) / PAGE_SIZE;
        page = std::min(page, pageCount - 1);  // 訂單變少時停在最後一頁
        const std::size_t begin = page * PAGE_SIZE;
        const std::size_t end = std::min(begin + PAGE_SIZE, orders.size());
        std::vector<std::vector<std::string>> rows;
        for (std::size_t i = begin; i < end; ++i) {
            const OrderRecord order = orders[i];
            rows.push_back({
                keys.add([order, storeId](ui::Io& actionIo) { showOrderDetails(actionIo, order, storeId); }) + " 詳情",
                order.id + (order.note.empty() ? "" : " 📝"),  // 有顧客備註的訂單加 📝，詳情裡看內容
                order.nickname,
                std::to_string(blacklist::store().recordCount(order.studentId)),
                order.orderedAt,
                money(order.totalPrice) + (order.refunded > 0 ? ui::t("（已退款 ", " (refunded ") +
                                                                    money(order.refunded) + ui::t("）", ")")
                                                              : ""),
            });
        }
        std::istringstream table(ui::renderTable(
            {ui::t("開啟", "Open"), ui::t("店家訂單", "Store order"), ui::t("顧客", "Customer"),
             ui::t("奧客紀錄", "Blacklist"), ui::t("訂餐時間", "Ordered at"),
             ui::t("總金額", "Total")},
            rows));
        std::string line;
        while (std::getline(table, line)) {
            screen.push_back(std::move(line));
        }
        screen.push_back(ui::paint(ui::t("📝 表示顧客有寫備註，開啟詳情查看", "📝 = the customer left a note; open details to read it"),
                                   ui::color::GRAY));
        screen.push_back(ui::t("第 ", "Page ") + std::to_string(page + 1) + "/" + std::to_string(pageCount));
        if (page > 0) {
            screen.push_back(keys.add([&page](ui::Io&) { --page; }) + " " + ui::t("上一頁", "Previous page"));
        }
        if (page + 1 < pageCount) {
            screen.push_back(keys.add([&page](ui::Io&) { ++page; }) + " " + ui::t("下一頁", "Next page"));
        }
        return screen;
    });
}

}  // namespace

bool loadOrders(const std::filesystem::path& path, std::vector<OrderRecord>& orders, std::string& error) {
    return loadOrders(path, -1, orders, error);
}

bool loadOrders(const std::filesystem::path& path, int storeId, std::vector<OrderRecord>& orders,
                std::string& error) {
    orders.clear();
    error.clear();
    const auto fail = [&orders, &error](const std::string& message) {
        orders.clear();
        error = message;
        return false;
    };

    std::error_code fileError;
    const bool exists = std::filesystem::exists(path, fileError);
    if (fileError) {
        return fail("無法檢查訂單資料檔：" + fileError.message());
    }
    if (!exists) {
        return true;
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return fail("無法讀取訂單資料檔。");
    }

    std::string line;
    if (!std::getline(input, line)) {
        if (input.eof()) {
            return true;
        }
        return fail("讀取訂單資料檔失敗。");
    }
    const std::vector<std::string> header = splitCustomerFields(line);
    if (header.size() != 3 || header[0] != "CUSTOMER_ORDERS" || header[1] != "1") {
        return fail("資料檔第 1 行標題格式錯誤。");
    }
    const std::optional<int> nextId = common::parseInt(header[2]);
    if (!nextId || *nextId <= 0) {
        return fail("資料檔第 1 行標題格式錯誤。");
    }

    // 顧客備註存在 order_notes 自己的檔案，整份讀一次再依逐店訂單編號對應；
    // 備註檔讀不到或格式錯誤時當作沒有備註，不影響訂單歷史
    std::string notesError;
    const std::map<int, std::string> notes = order_notes::loadAll(notesError).value_or(std::map<int, std::string>{});

    std::string studentId;
    std::string orderedAt;
    int currentStoreId = 0;
    int currentStoreOrderId = 0;
    bool currentStoreCompleted = false;
    bool currentStoreDelivering = false;
    bool currentStoreCancelled = false;
    int currentStoreTotal = 0;
    int currentItemSubtotal = 0;
    int currentItemDiscount = 0;
    std::string currentItemSummary;
    bool pendingStore = false;

    auto appendPendingStore = [&]() {
        if (!pendingStore || (storeId >= 0 && currentStoreId != storeId)) {
            pendingStore = false;
            currentItemSummary.clear();
            return;
        }
        OrderRecord order;
        order.id = "#" + std::to_string(currentStoreOrderId);
        order.studentId = studentId;
        const std::optional<common::User> customer =
            account::findUser(account::DEFAULT_PATH, studentId);
        order.nickname = customer ? customer->nickname : "顧客";
        order.courier = "未指派";
        order.items = currentItemSummary;
        order.orderedAt = orderedAt;
        order.status = currentStoreCancelled    ? OrderStatus::Cancelled
                       : currentStoreCompleted  ? OrderStatus::Completed
                       : currentStoreDelivering ? OrderStatus::Delivering
                                                : OrderStatus::Pending;
        order.totalPrice = currentStoreTotal;
        customer_orders::StoreOrder shop;  // 退款上限跟財務報表、顧客記帳用同一個算法
        shop.id = currentStoreOrderId;
        shop.itemSubtotal = currentItemSubtotal;
        shop.itemDiscount = currentItemDiscount;
        order.refunded = customer_orders::approvedRefund(shop);
        if (const auto note = notes.find(currentStoreOrderId); note != notes.end()) {
            order.note = note->second;
        }
        orders.push_back(std::move(order));
        pendingStore = false;
        currentItemSummary.clear();
    };

    std::size_t lineNumber = 1;
    while (std::getline(input, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::vector<std::string> fields = splitCustomerFields(line);
        if (fields.empty()) {
            return fail("資料檔第 " + std::to_string(lineNumber) + " 行格式錯誤。");
        }
        if (fields[0] == "O") {
            appendPendingStore();
            if (fields.size() != 12) {
                return fail("資料檔第 " + std::to_string(lineNumber) + " 行欄位資料錯誤。");
            }
            studentId = account::normalizeStudentId(fields[2]);
            orderedAt = fields[3];
            if (!account::isValidStudentId(studentId) || orderedAt.empty()) {
                return fail("資料檔第 " + std::to_string(lineNumber) + " 行欄位資料錯誤。");
            }
        } else if (fields[0] == "S") {
            appendPendingStore();
            // 第 13 欄是開始外送時間（較新的資料才有）
            if (fields.size() != 12 && fields.size() != 13) {
                return fail("資料檔第 " + std::to_string(lineNumber) + " 行欄位資料錯誤。");
            }
            const std::optional<int> storeOrderId = common::parseInt(fields[2]);
            const std::optional<int> parsedStoreId = common::parseInt(fields[3]);
            const std::optional<int> totalPaid = common::parseInt(fields[10]);
            const std::optional<int> itemSubtotal = common::parseInt(fields[5]);
            const std::optional<int> itemDiscount = common::parseInt(fields[8]);
            if (!storeOrderId || *storeOrderId <= 0 || !parsedStoreId || *parsedStoreId <= 0 ||
                !totalPaid || *totalPaid < 0 || !itemSubtotal || !itemDiscount ||
                (fields[11] != "PAID" && fields[11] != "DELIVERING" && fields[11] != "COMPLETED" &&
                 fields[11] != "CANCELLED")) {
                return fail("資料檔第 " + std::to_string(lineNumber) + " 行欄位資料錯誤。");
            }
            currentStoreOrderId = *storeOrderId;
            currentStoreId = *parsedStoreId;
            currentStoreCompleted = fields[11] == "COMPLETED";
            currentStoreDelivering = fields[11] == "DELIVERING";
            currentStoreCancelled = fields[11] == "CANCELLED";
            currentStoreTotal = *totalPaid;
            currentItemSubtotal = *itemSubtotal;
            currentItemDiscount = *itemDiscount;
            currentItemSummary.clear();
            pendingStore = true;
        } else if (fields[0] == "L") {
            if (fields.size() != 6) {
                return fail("資料檔第 " + std::to_string(lineNumber) + " 行欄位資料錯誤。");
            }
            const std::optional<int> lineStoreOrderId = common::parseInt(fields[1]);
            const std::optional<int> quantity = common::parseInt(fields[5]);
            if (!lineStoreOrderId || *lineStoreOrderId != currentStoreOrderId ||
                !quantity || *quantity <= 0 || fields[3].empty()) {
                return fail("資料檔第 " + std::to_string(lineNumber) + " 行欄位資料錯誤。");
            }
            if (!currentItemSummary.empty()) {
                currentItemSummary += "；";
            }
            currentItemSummary += fields[3] + " ×" + std::to_string(*quantity);
        } else if (fields[0] == "B" || fields[0] == "R") {
            // B 列、R 列（棄單轉賣紀錄）跟店家訂單紀錄無關，略過
            appendPendingStore();
        } else {
            return fail("資料檔第 " + std::to_string(lineNumber) + " 行格式錯誤。");
        }
    }
    appendPendingStore();
    if (input.bad()) {
        return fail("讀取訂單資料檔失敗。");
    }

    std::sort(orders.begin(), orders.end(), [](const OrderRecord& left, const OrderRecord& right) {
        if (left.orderedAt != right.orderedAt) {
            return left.orderedAt > right.orderedAt;
        }
        return left.id > right.id;
    });
    return true;
}

void registerOrderHistoryFeature() {
    ui::registerFeature(ui::Feature::StoreOrders, [](ui::Io& io) {
        // 訂單每次都直接讀檔；售後結果和奧客紀錄也在進入時重新讀，看得到其他視窗剛改的
        complaint::complaints().reload();
        blacklist::store().refresh();
        std::vector<OrderRecord> orders;
        std::string error;
        const std::optional<int> currentStoreId = store_account::currentStoreId();
        const int storeId = currentStoreId ? *currentStoreId : 0;
        if (!loadOrders("data/customer_orders.txt", storeId, orders, error)) {
            ui::runScreen(io, [&](ui::Hotkeys&) {
                return ui::Block{ui::paint(ui::t("訂單資料載入失敗：", "Failed to load order records: ") + error,
                                            ui::color::RED)};
            });
            return;
        }
        showHistory(io, "data/customer_orders.txt", storeId, std::move(orders));
    });
}

}  // namespace order_history
