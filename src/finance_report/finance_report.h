#ifndef FINANCE_REPORT_FINANCE_REPORT_H
#define FINANCE_REPORT_FINANCE_REPORT_H

#include <string>
#include <vector>

#include "customer_orders/customer_orders.h"
#include "schedule/schedule.h"

namespace finance_report {

enum class PeriodType {
    Month,
    Quarter,
    Year,
};

struct PeriodRange {
    int startYear = 2026;
    int startPart = 1;
    int endYear = 2026;
    int endPart = 12;
};

struct PeriodRow {
    std::string label;
    int netSales = 0;
    int orderCount = 0;
    int refunds = 0;  // 這一期訂單已同意的客訴退款（已從 netSales 扣掉）
};

struct HotItem {
    std::string name;
    int quantity = 0;
    int grossSales = 0;
};

bool validRange(PeriodType type, const PeriodRange& range);
int periodCount(PeriodType type, const PeriodRange& range);
std::vector<PeriodRow> aggregate(const customer_orders::OrderStore& store, int storeId,
                                 PeriodType type, const PeriodRange& range);
std::vector<HotItem> hotItems(const customer_orders::OrderStore& store, int storeId,
                              PeriodType type, const PeriodRange& range);
int todayRevenue(const customer_orders::OrderStore& store, int storeId, schedule::Minutes now);

}  // namespace finance_report

#endif
