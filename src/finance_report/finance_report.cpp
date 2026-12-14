#include "finance_report/finance_report.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <map>
#include <utility>

#include "complaint/complaint.h"

namespace finance_report {

namespace {

struct ItemKey {
    int itemId = 0;
    std::string name;

    bool operator<(const ItemKey& other) const {
        if (itemId != other.itemId) {
            return itemId < other.itemId;
        }
        return name < other.name;
    }
};

bool inRange(PeriodType type, int year, int part, const PeriodRange& range) {
    const int key = year * 16 + part;
    const int start = range.startYear * 16 + range.startPart;
    const int end = range.endYear * 16 + range.endPart;
    if (type == PeriodType::Year) {
        return year >= range.startYear && year <= range.endYear;
    }
    return key >= start && key <= end;
}

int periodPart(PeriodType type, int month) {
    if (type == PeriodType::Month) {
        return month;
    }
    if (type == PeriodType::Quarter) {
        return (month - 1) / 3 + 1;
    }
    return 1;
}

std::string monthLabel(int year, int month) {
    return std::to_string(year) + "-" + (month < 10 ? "0" : "") + std::to_string(month);
}

std::string quarterLabel(int year, int quarter) {
    return std::to_string(year) + " Q" + std::to_string(quarter);
}

bool addAmount(int amount, int& total) {
    if (amount < 0 || total > std::numeric_limits<int>::max() - amount) {
        return false;
    }
    total += amount;
    return true;
}

// 這筆逐店訂單已同意的客訴退款，最多扣到淨額 0（運費、小費不在報表內）
int refundOf(const customer_orders::StoreOrder& shop, int net) {
    const complaint::Complaint* c = complaint::complaints().ofOrder(shop.id);
    const int refund = c && c->status == complaint::Status::Accepted ? c->refund : 0;
    return std::clamp(refund, 0, std::max(net, 0));
}

void collect(const customer_orders::OrderStore& store, int storeId, PeriodType type,
             const PeriodRange& range, std::map<int, PeriodRow>& rows,
             std::map<ItemKey, HotItem>& items) {
    for (const customer_orders::OrderRecord* order : store.ofStore(storeId)) {
        const auto time = schedule::parseTime(order->orderedAt);
        if (!time) {
            continue;
        }
        const auto day = std::chrono::floor<std::chrono::days>(*time);
        const std::chrono::year_month_day ymd{day};
        const int year = static_cast<int>(ymd.year());
        const unsigned month = static_cast<unsigned>(ymd.month());
        const int part = periodPart(type, static_cast<int>(month));
        if (!inRange(type, year, part, range)) {
            continue;
        }

        for (const customer_orders::StoreOrder& shop : order->stores) {
            if (shop.storeId != storeId ||
                (shop.status != customer_orders::OrderStatus::Paid &&
                 shop.status != customer_orders::OrderStatus::Delivering &&
                 shop.status != customer_orders::OrderStatus::Completed)) {
                continue;
            }
            const int key = type == PeriodType::Year ? year
                           : year * 16 + part;
            PeriodRow& row = rows[key];
            const int net = shop.itemSubtotal - shop.itemDiscount;
            const int refund = refundOf(shop, net);
            if (net >= 0) {
                addAmount(net - refund, row.netSales);
            }
            addAmount(refund, row.refunds);
            ++row.orderCount;

            for (const customer_orders::OrderLine& line : shop.items) {
                ItemKey itemKey{line.itemId, line.itemName};
                HotItem& item = items[itemKey];
                item.name = line.itemName;
                item.quantity += line.quantity;
                addAmount(line.unitPrice * line.quantity, item.grossSales);
            }
        }
    }
}

}  // namespace

bool validRange(PeriodType type, const PeriodRange& range) {
    if (range.startYear < 2000 || range.startYear > 2100 ||
        range.endYear < 2000 || range.endYear > 2100) {
        return false;
    }
    if (range.startYear > range.endYear ||
        (range.startYear == range.endYear &&
         range.startPart > range.endPart)) {
        return false;
    }
    if (type == PeriodType::Month) {
        return range.startPart >= 1 && range.startPart <= 12 &&
               range.endPart >= 1 && range.endPart <= 12;
    }
    if (type == PeriodType::Quarter) {
        return range.startPart >= 1 && range.startPart <= 4 &&
               range.endPart >= 1 && range.endPart <= 4;
    }
    return true;
}

int periodCount(PeriodType type, const PeriodRange& range) {
    if (type == PeriodType::Month) {
        return (range.endYear - range.startYear) * 12 +
               range.endPart - range.startPart + 1;
    }
    if (type == PeriodType::Quarter) {
        return (range.endYear - range.startYear) * 4 +
               range.endPart - range.startPart + 1;
    }
    return range.endYear - range.startYear + 1;
}

std::vector<PeriodRow> aggregate(const customer_orders::OrderStore& store, int storeId,
                                 PeriodType type, const PeriodRange& range) {
    std::vector<PeriodRow> result;
    if (!validRange(type, range)) {
        return result;
    }

    std::map<int, PeriodRow> rows;
    std::map<ItemKey, HotItem> unused;
    collect(store, storeId, type, range, rows, unused);

    int currentYear = range.startYear;
    int currentPart = range.startPart;
    while (true) {
        PeriodRow row;
        if (type == PeriodType::Month) {
            row.label = monthLabel(currentYear, currentPart);
        } else if (type == PeriodType::Quarter) {
            row.label = quarterLabel(currentYear, currentPart);
        } else {
            row.label = std::to_string(currentYear);
        }
        const int key = type == PeriodType::Year ? currentYear
                       : currentYear * 16 + currentPart;
        const auto found = rows.find(key);
        if (found != rows.end()) {
            row.netSales = found->second.netSales;
            row.orderCount = found->second.orderCount;
            row.refunds = found->second.refunds;
        }
        result.push_back(row);

        if (type == PeriodType::Year && currentYear == range.endYear) {
            break;
        }
        if (type != PeriodType::Year && currentYear == range.endYear && currentPart == range.endPart) {
            break;
        }
        ++currentPart;
        if (type == PeriodType::Month && currentPart > 12) {
            currentPart = 1;
            ++currentYear;
        } else if (type == PeriodType::Quarter && currentPart > 4) {
            currentPart = 1;
            ++currentYear;
        } else if (type == PeriodType::Year) {
            ++currentYear;
        }
    }
    return result;
}

std::vector<HotItem> hotItems(const customer_orders::OrderStore& store, int storeId,
                              PeriodType type, const PeriodRange& range) {
    std::map<int, PeriodRow> unused;
    std::map<ItemKey, HotItem> items;
    if (validRange(type, range)) {
        collect(store, storeId, type, range, unused, items);
    }
    std::vector<HotItem> result;
    for (const auto& [key, item] : items) {
        result.push_back(item);
    }
    std::sort(result.begin(), result.end(), [](const HotItem& left, const HotItem& right) {
        if (left.quantity != right.quantity) {
            return left.quantity > right.quantity;
        }
        if (left.grossSales != right.grossSales) {
            return left.grossSales > right.grossSales;
        }
        return left.name < right.name;
    });
    if (result.size() > 5) {
        result.resize(5);
    }
    return result;
}

int todayRevenue(const customer_orders::OrderStore& store, int storeId, schedule::Minutes now) {
    const auto today = std::chrono::floor<std::chrono::days>(now);
    int result = 0;
    for (const customer_orders::OrderRecord* order : store.ofStore(storeId)) {
        const auto time = schedule::parseTime(order->orderedAt);
        if (!time || std::chrono::floor<std::chrono::days>(*time) != today) {
            continue;
        }
        for (const customer_orders::StoreOrder& shop : order->stores) {
            if (shop.storeId == storeId &&
                (shop.status == customer_orders::OrderStatus::Paid ||
                 shop.status == customer_orders::OrderStatus::Delivering ||
                 shop.status == customer_orders::OrderStatus::Completed)) {
                const int net = shop.itemSubtotal - shop.itemDiscount;
                addAmount(net - refundOf(shop, net), result);
            }
        }
    }
    return result;
}

}  // namespace finance_report
