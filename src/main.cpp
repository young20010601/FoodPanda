#include "ui/app.h"

#include <iostream>

#include "accept_orders/screen.h"
#include "ads/screen.h"
#include "account/screen.h"
#include "blacklist/screen.h"
#include "cart/screen.h"
#include "complaint/screen.h"
#include "complaint_review/screen.h"
#include "customer_chat/screen.h"
#include "customer_orders/screen.h"
#include "distance/screen.h"
#include "filter/screen.h"
#include "finance_report/screen.h"
#include "menu/screen.h"
#include "order_history/order_history.h"
#include "order_notes/screen.h"
#include "payment/screen.h"
#include "partners/screen.h"
#include "pickup/screen.h"
#include "prep_time/screen.h"
#include "review/screen.h"
#include "review_reply/screen.h"
#include "ranking/ranking.h"
#include "roulette/screen.h"
#include "schedule/screen.h"
#include "search/screen.h"
#include "store_account/screen.h"
#include "ui/widgets.h"

int main() {
    // 主選單（選擇前台或後台）由 ui 模組負責；各模組用 ui::registerFeature 接上功能
    account::registerAccountFeature();
    payment::registerPaymentFeature();
    menu::registerMenuFeature();
    roulette::registerRouletteFeature();
    partners::registerPartnersFeature();
    search::registerSearchFeature();
    distance::registerDistanceFeature();
    cart::registerCartFeatures();
    blacklist::registerBlacklistFeature();
    order_history::registerOrderHistoryFeature();
    ranking::registerRankingFeature();
    schedule::registerScheduleFeature();  // 要在 menu 之後：預約要查店家和餐點
    pickup::registerPickupFeature();      // 要在 schedule 之後：🔔 要算到時間的預約
    complaint::registerComplaintFeature();  // 要在 menu 之後：客訴要選店家
    complaint_review::registerComplaintReviewFeature();  // 要在 complaint 之後：客訴要先讀檔
    customer_orders::registerCustomerOrdersFeature();
    accept_orders::registerAcceptOrdersFeature();  // 要在 customer_orders 之後：待接訂單要讀顧客訂單
    order_notes::registerOrderNotesFeature();  // 要在 customer_orders 之後：備註頁要讀顧客訂單
    customer_chat::registerCustomerChatFeature();  // 要在 customer_orders、pickup 之後：聊天室要讀訂單、發 🔔 通知
    prep_time::registerPrepTimeFeature();  // 要在 menu、customer_orders 之後：外送倒數要查店家和訂單
    review::registerReviewFeature();  // 要在 menu 之後：看評論要選店家
    review_reply::registerReviewReplyFeature();  // 要在 review 之後：評論要先讀檔
    filter::registerFilterFeature();  // 要在 menu、review 之後：篩選要看店家和評分
    ads::registerAdsFeature();
    store_account::registerStoreAccountFeature();
    finance_report::registerFinanceReportFeature();
    // 全部模組都讀好資料後：把程式關著時已經到時間的預約補送出成訂單（要在 customer_orders 之後）
    schedule::submitDueReservations();
    ui::Io io{std::cin, std::cout};
    ui::runApp(io);
    std::cout << ui::t("再見！", "Goodbye!") << '\n';
}
