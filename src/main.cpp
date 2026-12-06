#include "account/screen.h"
#include "ui/app.h"

#include <iostream>

#include "admin/order_history.h"

int main() {
    account::registerAccountFeature();

    // 主選單（選擇前台或後台）由 ui 模組負責；各模組用 ui::registerFeature 接上功能
    admin::registerOrderHistoryFeature();
    ui::Io io{std::cin, std::cout};
    ui::runApp(io);
    std::cout << "再見！\n";
}
