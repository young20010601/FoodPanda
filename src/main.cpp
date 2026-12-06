#include "ui/app.h"

#include <iostream>

#include "account/screen.h"
#include "admin/order_history.h"
#include "menu/screen.h"
#include "ranking/ranking.h"

int main() {
    // 主選單（選擇前台或後台）由 ui 模組負責；各模組用 ui::registerFeature 接上功能
    account::registerAccountFeature();
    admin::registerOrderHistoryFeature();
    menu::registerMenuFeature();
    ranking::registerRankingFeature();
    ui::Io io{std::cin, std::cout};
    ui::runApp(io);
    std::cout << "再見！\n";
}
