#ifndef UI_FEATURES_H
#define UI_FEATURES_H

#include <functional>
#include <string>

#include "ui/widgets.h"

namespace ui {

// 架構表上的每個功能都有一個編號。介面只負責「在哪裡出現」，
// 功能本身由負責的模組用 registerFeature 接上。
enum class Feature {
    // ── 前台（顧客）──
    Register,        // 帳號註冊（學生帳號）
    Search,          // 搜尋店家、餐點
    Menu,            // 菜單
    Filter,          // 篩選（$、類型、評論…）
    Reviews,         // 評論功能（排序）
    Recommend,       // 優先推薦店家（優惠、地點近）
    Favorites,       // 收藏店家
    Partners,        // 合作商家
    Roulette,        // 轉盤（先篩選再隨機決定）
    Distance,        // 距離（自動評估）
    DeptRanking,     // 系所排行榜
    AbandonedDeals,  // 棄單（8 折優惠）
    Cart,            // 購物車
    MergeOrder,      // 併單
    Discount,        // 折價（自動求最低價）
    Payment,         // 付款系統（綁定信用卡）
    PlaceOrder,      // 點餐（外帶自取）
    OrderHistory,    // 訂單歷史（記帳、訂單分析）
    DeliveryMap,     // 地圖（送餐路線＋送餐時間）
    PickupReminder,  // 取餐提醒
    ScheduledOrder,  // 訂餐提醒（指定時間）
    Complaint,       // 客訴
    StoreChat,       // 店家訊息（顧客跟店家的訂單聊天室，customer_chat 模組）
    // ── 後台（店家）──
    AcceptOrders,    // 接單系統
    StoreOrders,     // 訂單歷史紀錄
    PrepTime,        // 預計備餐時間
    OrderNotes,      // 備註
    MenuEdit,        // 菜單變動（庫存、新品）
    ReplyReviews,    // 回覆評論
    CustomerChat,    // 顧客溝通系統
    RefundReview,    // 客訴退款審核
    Blacklist,       // 匿名奧客紀錄（客訴次數、暱稱）
    Ads,             // 廣告投放
    FinanceReport,   // 財務報表（篩選、產品分析、發票）
    UserLog,         // 使用者紀錄
};

struct FeatureName {
    std::string zh;
    std::string en;
};
FeatureName featureName(Feature feature);

using Handler = std::function<void(Io&)>;
using BackendAuthenticator = std::function<bool(Io&)>;
using BackendLogoutHandler = std::function<void()>;
// 把功能接到介面上；同一個功能再註冊一次會覆蓋前一次
void registerFeature(Feature feature, Handler handler);
bool isRegistered(Feature feature);
// 設定後台登入與登出流程，所有後台畫面都經過同一個驗證入口
void setBackendAccessHandlers(BackendAuthenticator authenticate, BackendLogoutHandler logout);
void runWithBackendAccess(Io& io, Handler handler);
// 設定前台（顧客）登入與登出流程：進前台前先驗證，驗證失敗（取消）就不進前台，離開前台時登出。
// 沒設定時前台不用登入（例如只測介面的測試）
using FrontendAuthenticator = std::function<bool(Io&)>;
using FrontendLogoutHandler = std::function<void()>;
void setFrontendAccessHandlers(FrontendAuthenticator authenticate, FrontendLogoutHandler logout);
void runWithFrontendAccess(Io& io, Handler handler);
// 開啟功能畫面；還沒接上的功能會顯示「尚未開放」
// item 是使用者在畫面上點的對象（例如店名、分類、訂單編號），功能裡用 selectedItem() 讀
void openFeature(Io& io, Feature feature, const std::string& item = "");
// 最近一次 openFeature 傳入的 item
const std::string& selectedItem();
// 產生「開啟某功能」的動作，給 Hotkeys::add 用
Action opener(Feature feature, const std::string& item = "");

}  // namespace ui

#endif
