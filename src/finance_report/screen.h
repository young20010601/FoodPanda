#ifndef FINANCE_REPORT_SCREEN_H
#define FINANCE_REPORT_SCREEN_H

#include "customer_orders/customer_orders.h"
#include "ui/widgets.h"

namespace finance_report {

void registerFinanceReportFeature();
void runFinanceReport(ui::Io& io, customer_orders::OrderStore& store);

}  // namespace finance_report

#endif
