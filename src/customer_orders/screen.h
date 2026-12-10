#ifndef CUSTOMER_ORDERS_SCREEN_H
#define CUSTOMER_ORDERS_SCREEN_H

#include <filesystem>
#include <string>

#include "customer_orders/customer_orders.h"
#include "schedule/screen.h"
#include "ui/widgets.h"

namespace customer_orders {

void runCustomerOrders(ui::Io& io, OrderStore& store, const schedule::Clock& clock);
void registerCustomerOrdersFeature(const std::filesystem::path& path = DEFAULT_PATH);
std::string budgetAlert(const std::string& studentId, schedule::Minutes now);

}  // namespace customer_orders

#endif
