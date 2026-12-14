#include "finance_report/screen.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include "common/input.h"
#include "complaint/complaint.h"
#include "finance_report/finance_report.h"
#include "store_account/screen.h"
#include "ui/app.h"
#include "ui/features.h"

namespace finance_report {

namespace {

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }
constexpr std::size_t PAGE_SIZE = 12;

std::optional<int> readChoice(ui::Io& io, const std::string& prompt, int min, int max) {
    while (true) {
        const auto line = ui::readLine(io, prompt);
        if (!line) {
            return std::nullopt;
        }
        const auto value = common::parseInt(*line);
        if (value && *value >= min && *value <= max) {
            return value;
        }
        io.out << ui::paint(ui::t("請輸入有效的數字。", "Enter a valid number."),
                            ui::color::RED) << '\n';
    }
}

std::string money(int amount) {
    std::string digits = std::to_string(amount);
    for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) {
        digits.insert(static_cast<std::size_t>(i), ",");
    }
    return "$" + digits;
}

std::string periodName(PeriodType type) {
    switch (type) {
        case PeriodType::Month: return ui::t("月份", "Month");
        case PeriodType::Quarter: return ui::t("季度", "Quarter");
        case PeriodType::Year: return ui::t("年份", "Year");
    }
    return "";
}

std::optional<PeriodRange> readRange(ui::Io& io, PeriodType type) {
    PeriodRange range;
    if (type == PeriodType::Month) {
        const auto startYear = readChoice(io, ui::t("起始年份：", "Start year: "), 2000, 2100);
        if (!startYear) return std::nullopt;
        const auto startMonth = readChoice(io, ui::t("起始月份（1-12）：", "Start month (1-12): "), 1, 12);
        if (!startMonth) return std::nullopt;
        const auto endYear = readChoice(io, ui::t("結束年份：", "End year: "), 2000, 2100);
        if (!endYear) return std::nullopt;
        const auto endMonth = readChoice(io, ui::t("結束月份（1-12）：", "End month (1-12): "), 1, 12);
        if (!endMonth) return std::nullopt;
        range = {*startYear, *startMonth, *endYear, *endMonth};
    } else if (type == PeriodType::Quarter) {
        const auto startYear = readChoice(io, ui::t("起始年份：", "Start year: "), 2000, 2100);
        if (!startYear) return std::nullopt;
        const auto startQuarter = readChoice(io, ui::t("起始季度（1-4）：", "Start quarter (1-4): "), 1, 4);
        if (!startQuarter) return std::nullopt;
        const auto endYear = readChoice(io, ui::t("結束年份：", "End year: "), 2000, 2100);
        if (!endYear) return std::nullopt;
        const auto endQuarter = readChoice(io, ui::t("結束季度（1-4）：", "End quarter (1-4): "), 1, 4);
        if (!endQuarter) return std::nullopt;
        range = {*startYear, *startQuarter, *endYear, *endQuarter};
    } else {
        const auto startYear = readChoice(io, ui::t("起始年份：", "Start year: "), 2000, 2100);
        if (!startYear) return std::nullopt;
        const auto endYear = readChoice(io, ui::t("結束年份：", "End year: "), 2000, 2100);
        if (!endYear) return std::nullopt;
        range = {*startYear, 1, *endYear, 1};
    }
    if (!validRange(type, range)) {
        io.out << ui::paint(ui::t("起始期間不可晚於結束期間。", "Start period cannot follow end period."),
                            ui::color::RED) << '\n';
        return std::nullopt;
    }
    return range;
}

PeriodRange defaultRange(PeriodType type) {
    const auto now = schedule::nowTaipei();
    const auto day = std::chrono::floor<std::chrono::days>(now);
    const std::chrono::year_month_day ymd{day};
    const int year = static_cast<int>(ymd.year());
    const int month = static_cast<unsigned>(ymd.month());
    if (type == PeriodType::Month) {
        int startYear = year;
        int startMonth = month - 11;
        if (startMonth <= 0) {
            startMonth += 12;
            --startYear;
        }
        return {startYear, startMonth, year, month};
    }
    if (type == PeriodType::Quarter) {
        int quarter = (month - 1) / 3 + 1;
        int startQuarter = quarter - 7;
        int startYear = year;
        while (startQuarter <= 0) {
            startQuarter += 4;
            --startYear;
        }
        return {startYear, startQuarter, year, quarter};
    }
    return {year - 4, 1, year, 1};
}

ui::Block renderReport(ui::Hotkeys& keys, customer_orders::OrderStore& store,
                       int storeId, PeriodType& type, PeriodRange& range,
                       std::size_t& page, std::string& notice) {
    ui::Block content;
    const common::Store* storeInfo = store_account::currentStore();
    if (storeInfo == nullptr) {
        content.push_back(ui::paint(ui::t("請先登入店家帳號。", "Log in to a store account first."),
                                    ui::color::RED));
        return ui::box(content, boxWidth(), ui::color::LINE, ui::t("財務報表", "Finance"));
    }

    content.push_back(ui::paint(ui::t("店家：", "Store: ") + storeInfo->name, ui::color::BOLD));
    content.push_back(ui::t("淨銷售額：餐點小計－餐點折扣（不含運費與小費）",
                            "Net sales: item subtotal - item discount (excluding delivery and tip)."));
    content.push_back(ui::paint(ui::t("已包含 Paid／Delivering／Completed，已扣除同意的客訴退款（退款最多扣到該筆淨額）。",
                                      "Includes Paid/Delivering/Completed, minus approved complaint refunds."),
                                ui::color::GRAY));
    content.push_back("");
    if (!notice.empty()) {
        content.push_back(ui::paint(notice, ui::color::GREEN));
        notice.clear();
        content.push_back("");
    }

    content.push_back(keys.add([&type, &range](ui::Io&) {
        type = PeriodType::Month;
        range = defaultRange(type);
    }) + " " + ui::t("月份", "Month"));
    content.push_back(keys.add([&type, &range](ui::Io&) {
        type = PeriodType::Quarter;
        range = defaultRange(type);
    }) + " " + ui::t("季度", "Quarter"));
    content.push_back(keys.add([&type, &range](ui::Io&) {
        type = PeriodType::Year;
        range = defaultRange(type);
    }) + " " + ui::t("年份", "Year"));
    content.push_back(keys.add([&range, &type, &notice](ui::Io& io) {
        const auto selected = readRange(io, type);
        if (selected) {
            range = *selected;
            notice = ui::t("已更新起訖期間。", "Date range updated.");
        }
    }) + " " + ui::t("自訂起訖", "Custom range"));

    std::vector<PeriodRow> rows = aggregate(store, storeId, type, range);
    const std::size_t pageCount = rows.empty() ? 1 :
                                  (rows.size() + PAGE_SIZE - 1) / PAGE_SIZE;
    if (page >= pageCount) {
        page = pageCount - 1;
    }
    const std::size_t begin = page * PAGE_SIZE;
    const std::size_t end = std::min(begin + PAGE_SIZE, rows.size());
    int maxSales = 0;
    for (std::size_t i = begin; i < end; ++i) {
        maxSales = std::max(maxSales, rows[i].netSales);
    }

    content.push_back("");
    content.push_back(ui::paint(periodName(type) + ui::t("報表", " report"), ui::color::BOLD));
    if (rows.empty()) {
        content.push_back(ui::paint(ui::t("區間不正確，請重新設定。", "Invalid range."),
                                    ui::color::RED));
    } else {
        for (std::size_t i = begin; i < end; ++i) {
            const PeriodRow& row = rows[i];
            const int barLength = maxSales == 0 ? 0 :
                                  static_cast<int>((static_cast<long long>(row.netSales) * 40) / maxSales);
            content.push_back(row.label + "  " + std::string(static_cast<std::size_t>(barLength), '#') +
                              " " + money(row.netSales));
            content.push_back("  " + std::to_string(row.orderCount) +
                              ui::t(" 筆，平均 ", " orders, average ") +
                              money(row.orderCount == 0 ? 0 : row.netSales / row.orderCount));
        }
        int refunds = 0;
        for (const PeriodRow& row : rows) {
            refunds += row.refunds;
        }
        content.push_back(ui::paint(ui::t("本區間退款 ", "Refunds in range ") + money(refunds), ui::color::RED));
    }

    if (pageCount > 1) {
        content.push_back("");
        content.push_back(ui::t("頁次：", "Page ") + std::to_string(page + 1) + "/" +
                          std::to_string(pageCount));
        if (page > 0) {
            content.push_back(keys.add([&page](ui::Io&) { --page; }) + " " +
                              ui::t("上一頁", "Previous"));
        }
        if (page + 1 < pageCount) {
            content.push_back(keys.add([&page](ui::Io&) { ++page; }) + " " +
                              ui::t("下一頁", "Next"));
        }
    }

    std::vector<HotItem> items = hotItems(store, storeId, type, range);
    content.push_back("");
    content.push_back(ui::paint(ui::t("熱門餐點前 5 名", "Top 5 items"), ui::color::BOLD));
    std::vector<std::string> headers = {
        ui::t("餐點", "Item"),
        ui::t("數量", "Qty"),
        ui::t("銷售額", "Sales"),
    };
    std::vector<std::vector<std::string>> table;
    for (const HotItem& item : items) {
        table.push_back({item.name, std::to_string(item.quantity), money(item.grossSales)});
    }
    if (table.empty()) {
        table.push_back({ui::t("無資料", "No data"), "0", "$0"});
    }
    content.push_back(ui::renderTable(headers, table));
    return ui::box(content, boxWidth(), ui::color::LINE, ui::t("店家財務報表", "Store finance"));
}

}  // namespace

void runFinanceReport(ui::Io& io, customer_orders::OrderStore& store) {
    const common::Store* current = store_account::currentStore();
    if (current == nullptr) {
        ui::runScreen(io, [](ui::Hotkeys&) {
            return ui::Block{ui::paint(ui::t("請先登入店家帳號。", "Log in to a store account first."),
                                       ui::color::RED)};
        });
        return;
    }

    PeriodType type = PeriodType::Month;
    PeriodRange range = defaultRange(type);
    std::size_t page = 0;
    std::string notice;
    const int storeId = current->id;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        return renderReport(keys, store, storeId, type, range, page, notice);
    });
}

void registerFinanceReportFeature() {
    ui::setRevenueCounter([]() {
        const common::Store* current = store_account::currentStore();
        if (current == nullptr) {
            return 0;
        }
        std::string refreshError;
        customer_orders::orders().refresh(refreshError);  // 每次畫後台首頁都重新讀檔，顧客剛確認收餐的營收算得到
        return todayRevenue(customer_orders::orders(), current->id, schedule::nowTaipei());
    });
    ui::registerFeature(ui::Feature::FinanceReport, [](ui::Io& io) {
        // 進入時重新讀檔：報表要用最新的訂單和退款結果；讀失敗時沿用手上的資料
        std::string refreshError;
        customer_orders::orders().refresh(refreshError);
        complaint::complaints().reload();
        runFinanceReport(io, customer_orders::orders());
    });
}

}  // namespace finance_report
