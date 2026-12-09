#include "order_history/order_history.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <fstream>
#include <set>
#include <sstream>
#include <system_error>
#include <utility>

#include "common/input.h"
#include "blacklist/screen.h"
#include "blacklist/blacklist.h"
#include "account/account.h"
#include "ui/features.h"

namespace order_history {

namespace {

constexpr std::array<const char*, 8> CSV_HEADER = {
    "id", "student_id", "nickname", "courier", "items", "ordered_at", "status", "total_price",
};

std::vector<OrderRecord> defaultOrders() {
    return {
        {"#1024", "B12902001", "示範同學", "陳先生", "雞腿便當 ×2；紅茶 ×1", "2026-12-06 15:10", OrderStatus::Pending, 230},
        {"#1023", "B12902002", "王小華", "李小姐", "排骨便當 ×1；滷蛋 ×1", "2026-12-06 14:40", OrderStatus::Preparing, 130},
        {"#1022", "B12902003", "陳怡君", "張先生", "控肉便當 ×1", "2026-12-06 13:15", OrderStatus::Delivering, 105},
        {"#1021", "B12902004", "周家豪", "林先生", "雞腿便當 ×1；冬瓜茶 ×1", "2026-12-05 19:25", OrderStatus::Completed, 145},
        {"#1020", "B12902005", "吳佩珊", "未指派", "排骨便當 ×2", "2026-12-04 12:05", OrderStatus::Cancelled, 180},
        {"#1019", "B12902006", "張雅婷", "未指派", "綜合滷味 ×1", "2026-12-02 18:30", OrderStatus::Refunded, 120},
        {"#1018", "B12902007", "黃俊傑", "蔡先生", "雞腿便當 ×1", "2026-11-29 11:42", OrderStatus::Completed, 100},
    };
}

const char* statusText(OrderStatus status) {
    switch (status) {
        case OrderStatus::Pending: return "待處理";
        case OrderStatus::Preparing: return "製作中";
        case OrderStatus::Delivering: return "配送中";
        case OrderStatus::Completed: return "已完成";
        case OrderStatus::Cancelled: return "已取消";
        case OrderStatus::Refunded: return "已退款";
    }
    return "";
}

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

bool parseStatus(const std::string& value, OrderStatus& status) {
    for (const auto candidate : {OrderStatus::Pending, OrderStatus::Preparing, OrderStatus::Delivering,
                                 OrderStatus::Completed, OrderStatus::Cancelled, OrderStatus::Refunded}) {
        if (value == statusText(candidate)) {
            status = candidate;
            return true;
        }
    }
    return false;
}

bool parseCsvRow(const std::string& line, std::vector<std::string>& fields) {
    fields.clear();
    std::string field;
    bool quoted = false;
    bool quoteClosed = false;

    for (std::size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (quoted) {
            if (ch != '"') {
                field.push_back(ch);
            } else if (i + 1 < line.size() && line[i + 1] == '"') {
                field.push_back('"');
                ++i;
            } else {
                quoted = false;
                quoteClosed = true;
            }
        } else if (quoteClosed) {
            if (ch != ',') {
                return false;
            }
            fields.push_back(std::move(field));
            field.clear();
            quoteClosed = false;
        } else if (ch == ',') {
            fields.push_back(std::move(field));
            field.clear();
        } else if (ch == '"') {
            if (!field.empty()) {
                return false;
            }
            quoted = true;
        } else {
            field.push_back(ch);
        }
    }

    if (quoted) {
        return false;
    }
    fields.push_back(std::move(field));
    return true;
}

bool parseDigits(const std::string& value, std::size_t start, std::size_t length, int& number) {
    for (std::size_t i = start; i < start + length; ++i) {
        if (value[i] < '0' || value[i] > '9') {
            return false;
        }
    }
    const char* begin = value.data() + start;
    const char* end = begin + length;
    const auto [ptr, error] = std::from_chars(begin, end, number);
    return error == std::errc() && ptr == end;
}

bool validTimestamp(const std::string& value) {
    if (value.size() != 16 || value[4] != '-' || value[7] != '-' || value[10] != ' ' || value[13] != ':') {
        return false;
    }
    int yearValue = 0;
    int monthValue = 0;
    int dayValue = 0;
    int hourValue = 0;
    int minuteValue = 0;
    if (!parseDigits(value, 0, 4, yearValue) || !parseDigits(value, 5, 2, monthValue) ||
        !parseDigits(value, 8, 2, dayValue) || !parseDigits(value, 11, 2, hourValue) ||
        !parseDigits(value, 14, 2, minuteValue)) {
        return false;
    }
    const std::chrono::year_month_day date{std::chrono::year{yearValue},
                                           std::chrono::month{static_cast<unsigned int>(monthValue)},
                                           std::chrono::day{static_cast<unsigned int>(dayValue)}};
    return date.ok() && hourValue >= 0 && hourValue <= 23 && minuteValue >= 0 && minuteValue <= 59;
}

bool parseOrder(const std::vector<std::string>& fields, OrderRecord& order) {
    if (fields.size() != CSV_HEADER.size() || fields[0].empty() || fields[1].empty() || fields[2].empty() ||
        fields[3].empty() || fields[4].empty() || !validTimestamp(fields[5]) ||
        !parseStatus(fields[6], order.status)) {
        return false;
    }
    const std::string studentId = account::normalizeStudentId(fields[1]);
    if (!account::isValidStudentId(studentId) || !account::isValidNickname(fields[2])) {
        return false;
    }
    const auto totalPrice = common::parseInt(fields[7]);
    if (!totalPrice || *totalPrice < 0) {
        return false;
    }
    order.id = fields[0];
    order.studentId = studentId;
    order.nickname = fields[2];
    order.courier = fields[3];
    order.items = fields[4];
    order.orderedAt = fields[5];
    order.totalPrice = *totalPrice;
    return true;
}

std::string csvField(const std::string& value) {
    std::string result = "\"";
    for (const char ch : value) {
        if (ch == '"') {
            result.push_back('"');
        }
        result.push_back(ch);
    }
    return result + '"';
}

void writeCsvRow(std::ostream& out, const OrderRecord& order) {
    out << csvField(order.id) << ',' << csvField(order.studentId) << ',' << csvField(order.nickname) << ','
        << csvField(order.courier) << ',' << csvField(order.items) << ',' << csvField(order.orderedAt) << ','
        << csvField(statusText(order.status))
        << ',' << order.totalPrice << '\n';
}

std::string money(int amount) {
    std::string digits = std::to_string(amount);
    for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) {
        digits.insert(static_cast<std::size_t>(i), ",");
    }
    return "$" + digits;
}

void showOrderDetails(ui::Io& io, const OrderRecord& order) {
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
        const ui::Block lines = {
            ui::t("顧客：", "Customer: ") + blacklist::maskedNickname(order.nickname),
            ui::t("奧客名：", "Blacklist names: ") + aliasSummary,
            ui::t("奧客紀錄：", "Blacklist records: ") +
                std::to_string(records.size()) + ui::t(" 筆", " records"),
            ui::t("外送員：", "Courier: ") + order.courier,
            ui::t("餐點：", "Items: ") + order.items,
            ui::t("訂餐時間：", "Ordered at: ") + order.orderedAt,
            ui::t("狀態：", "Status: ") + statusLabel(order.status),
            ui::t("總金額：", "Total: ") + money(order.totalPrice),
            keys.add([order](ui::Io& actionIo) {
                blacklist::runCustomerRecordScreen(
                    actionIo, order.studentId, order.nickname, order.orderedAt);
            }) + " " + ui::t("查看／新增奧客紀錄", "View/add blacklist record"),
        };
        std::size_t width = 64;
        for (const auto& line : lines) {
            width = std::max(width, ui::displayWidth(line) + 4);
        }
        return ui::box(lines, width, ui::color::LINE,
                       ui::t("訂單詳情 ", "Order details ") + order.id);
    });
}

void showHistory(ui::Io& io, const std::vector<OrderRecord>& orders) {
    constexpr std::size_t PAGE_SIZE = 5;
    std::size_t page = 0;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        ui::Block screen = {
            ui::paint(ui::t("訂單歷史紀錄", "Order history"), ui::color::BOLD),
            ui::paint(ui::t("本機資料（預設為範例資料；尚未串接實際下單）",
                            "Local records (sample data by default; order placement is not connected)."),
                      ui::color::GRAY),
        };
        if (orders.empty()) {
            screen.push_back(ui::t("目前沒有訂單紀錄。", "There are no order records."));
            return screen;
        }

        const std::size_t pageCount = (orders.size() + PAGE_SIZE - 1) / PAGE_SIZE;
        const std::size_t begin = page * PAGE_SIZE;
        const std::size_t end = std::min(begin + PAGE_SIZE, orders.size());
        std::vector<std::vector<std::string>> rows;
        for (std::size_t i = begin; i < end; ++i) {
            const OrderRecord order = orders[i];
            rows.push_back({
                keys.add([order](ui::Io& actionIo) { showOrderDetails(actionIo, order); }) + " 詳情",
                order.id,
                blacklist::maskedNickname(order.nickname),
                std::to_string(blacklist::store().recordCount(order.studentId)),
                order.orderedAt,
                money(order.totalPrice),
            });
        }
        std::istringstream table(ui::renderTable(
            {ui::t("開啟", "Open"), ui::t("訂單編號", "Order"), ui::t("顧客", "Customer"),
             ui::t("奧客紀錄", "Blacklist"), ui::t("訂餐時間", "Ordered at"),
             ui::t("總金額", "Total")},
            rows));
        std::string line;
        while (std::getline(table, line)) {
            screen.push_back(std::move(line));
        }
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

bool writeDefaultFile(const std::filesystem::path& path, std::vector<OrderRecord>& orders, std::string& error) {
    const auto parent = path.parent_path();
    std::error_code fileError;
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, fileError);
        if (fileError) {
            error = "無法建立資料夾：" + fileError.message();
            return false;
        }
    }

    orders = defaultOrders();
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        error = "無法建立訂單資料檔。";
        return false;
    }
    for (std::size_t i = 0; i < CSV_HEADER.size(); ++i) {
        if (i > 0) {
            output << ',';
        }
        output << CSV_HEADER[i];
    }
    output << '\n';
    for (const auto& order : orders) {
        writeCsvRow(output, order);
    }
    output.close();
    if (!output) {
        std::error_code removeError;
        std::filesystem::remove(path, removeError);
        error = "無法完整寫入預設訂單資料檔。";
        orders.clear();
        return false;
    }
    return true;
}

}  // namespace

bool loadOrders(const std::filesystem::path& path, std::vector<OrderRecord>& orders, std::string& error) {
    orders.clear();
    error.clear();

    std::error_code fileError;
    const bool exists = std::filesystem::exists(path, fileError);
    if (fileError) {
        error = "無法檢查訂單資料檔：" + fileError.message();
        return false;
    }
    if (!exists) {
        return writeDefaultFile(path, orders, error);
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "無法讀取訂單資料檔。";
        return false;
    }

    std::string line;
    if (!std::getline(input, line)) {
        if (input.eof()) {
            return true;
        }
        error = "讀取訂單資料檔失敗。";
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    std::vector<std::string> fields;
    if (!parseCsvRow(line, fields) || fields.size() != CSV_HEADER.size()) {
        error = "資料檔第 1 行標題格式錯誤。";
        return false;
    }
    for (std::size_t i = 0; i < CSV_HEADER.size(); ++i) {
        if (fields[i] != CSV_HEADER[i]) {
            error = "資料檔第 1 行標題格式錯誤。";
            return false;
        }
    }

    std::vector<OrderRecord> parsed;
    std::set<std::string> ids;
    std::size_t lineNumber = 1;
    while (std::getline(input, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!parseCsvRow(line, fields)) {
            error = "資料檔第 " + std::to_string(lineNumber) + " 行 CSV 格式錯誤。";
            return false;
        }
        OrderRecord order;
        if (!parseOrder(fields, order) || !ids.insert(order.id).second) {
            error = "資料檔第 " + std::to_string(lineNumber) + " 行欄位資料錯誤或訂單編號重複。";
            return false;
        }
        parsed.push_back(std::move(order));
    }
    if (input.bad()) {
        error = "讀取訂單資料檔失敗。";
        return false;
    }

    std::sort(parsed.begin(), parsed.end(), [](const OrderRecord& left, const OrderRecord& right) {
        if (left.orderedAt != right.orderedAt) {
            return left.orderedAt > right.orderedAt;
        }
        return left.id > right.id;
    });
    orders = std::move(parsed);
    return true;
}

void registerOrderHistoryFeature() {
    ui::registerFeature(ui::Feature::StoreOrders, [](ui::Io& io) {
        std::vector<OrderRecord> orders;
        std::string error;
        if (!loadOrders("data/order_history.csv", orders, error)) {
            ui::runScreen(io, [&](ui::Hotkeys&) {
                return ui::Block{ui::paint(ui::t("訂單資料載入失敗：", "Failed to load order records: ") + error,
                                            ui::color::RED)};
            });
            return;
        }
        showHistory(io, orders);
    });
}

}  // namespace order_history
