#include "ui/app.h"

#include <iostream>

#include "account/screen.h"
#include "menu/screen.h"
#include "order_history/order_history.h"
#include "ranking/ranking.h"

int main() {
    // 主選單（選擇前台或後台）由 ui 模組負責；各模組用 ui::registerFeature 接上功能
    account::registerAccountFeature();
    menu::registerMenuFeature();
    order_history::registerOrderHistoryFeature();
    ranking::registerRankingFeature();
    ui::Io io{std::cin, std::cout};
    ui::runApp(io);
    std::cout << "再見！\n";
}
