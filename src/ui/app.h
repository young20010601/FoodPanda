#ifndef UI_APP_H
#define UI_APP_H

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "ui/widgets.h"

namespace ui {

// ── 前台首頁要顯示的資料 ──
// 介面只負責畫，資料由各模組提供：模組準備好後呼叫 setHomeData 換掉示範資料
struct StoreCard {
    std::string icon;  // 一個 emoji，例如 "🍱"
    std::string name;
    int rating10 = 0;  // 評分乘以 10，例如 48 代表 4.8
    int reviews = 0;
    int minutes = 0;   // 預計送達分鐘
    int fee = 0;       // 外送費（元）
    int distanceM = 0;  // 距離（公尺）
    std::string promo;  // 優惠文字，可空白
};
// 店家卡片的「⭐ 評分 (評論數)  🛵 N 分」和「外送 $費用 · 距離」兩行文字（含顏色）：
// 首頁推薦卡和收藏店家畫面共用，格式保證一樣
std::string storeRatingLine(const StoreCard& s);
std::string storeFeeLine(const StoreCard& s);
struct PastOrder {
    std::string store;
    std::string item;
    int price = 0;
};
struct RankEntry {
    std::string dept;
    int orders = 0;
};
struct HomeData {
    std::string location;
    int reminders = 0;           // 未讀提醒數
    std::vector<StoreCard> recommended;
    std::vector<PastOrder> history;
    std::vector<RankEntry> ranking;
    std::string adTitle;         // 廣告欄位，空白表示沒有廣告
    std::string adDetail;
    int cartCount = 0;
    int cartTotal = 0;
    int deliveryMinutes = 0;     // 進行中外送的剩餘分鐘，0 表示沒有
};

// ── 後台儀表板要顯示的資料 ──
struct PendingOrder {
    std::string id;
    std::string items;
    int price = 0;
    bool delivery = true;  // false 表示自取
    std::string note;
};
struct StoreDashboard {
    std::string storeName;
    std::vector<PendingOrder> pending;
    int todayRevenue = 0;
    int todayOrders = 0;
    int rating10 = 0;
    int newReviews = 0;
    int unreadMessages = 0;
    int pendingRefunds = 0;
    std::vector<std::string> lowStock;  // 例如 "滷蛋 剩 3"
};

void setHomeData(const HomeData& data);
void setDashboard(const StoreDashboard& data);
// 只更新首頁廣告版位；標題是店名，兩欄皆空代表沒有廣告
void setHomeAdvertisement(const std::string& title, const std::string& detail);
// 登入後台時顯示目前登入的店家；空字串時使用儀表板資料中的店名
void setBackendStoreName(const std::string& name);
// 只更新首頁的系所排行榜（前三名），其他首頁資料不變；ranking 模組在排行變動時呼叫
void setRanking(const std::vector<RankEntry>& ranking);
// 只更新首頁的「為你推薦」店家卡（最多顯示 3 張），其他首頁資料不變；menu 模組啟動時呼叫
void setRecommended(const std::vector<StoreCard>& stores);
// 首頁 🔔 旁的提醒數改由 counter 提供（每次畫首頁時呼叫）；沒設定時顯示 HomeData::reminders。schedule 模組用它顯示已經到時間的預約數
void setReminderCounter(std::function<int()> counter);
// 後台「今日營收」卡片的數字由 counter 即時提供；沒設定時沿用 StoreDashboard::todayRevenue。
void setRevenueCounter(std::function<int()> counter);
// 後台「店家評分」卡片的評分（×10，例如 43 代表 4.3；0 表示沒有評論，顯示「尚無評論」）由 counter 即時提供；沒設定時沿用 StoreDashboard::rating10
void setRatingCounter(std::function<int()> counter);
// 後台「店家評分」卡片的「N 則評論待回覆」由 counter 即時提供；沒設定時沿用 StoreDashboard::newReviews
void setPendingReviewCounter(std::function<int()> counter);
// 後台「💵 客訴退款」卡片的「N 件待審核」由 counter 即時提供；沒設定時沿用 StoreDashboard::pendingRefunds
void setPendingRefundCounter(std::function<int()> counter);
// 後台「📩 顧客訊息」卡片的「N 則未讀」由 counter 即時提供；沒設定時沿用 StoreDashboard::unreadMessages（customer_chat 模組使用）
void setUnreadMessageCounter(std::function<int()> counter);
// 前台首頁「📩 店家訊息」按鈕旁的紅色未讀數由 counter 即時提供（0 不顯示）；沒設定時不顯示數字（customer_chat 模組使用）
void setCustomerUnreadMessageCounter(std::function<int()> counter);
// 後台「📦 今日訂單」的單數由 counter 即時提供；沒設定時沿用 StoreDashboard::todayOrders（accept_orders 模組使用）
void setOrderCountCounter(std::function<int()> counter);
// 後台「📥 待接訂單」由 provider 即時提供（每次畫後台時呼叫，最多畫前 3 筆、標題顯示總筆數）；
// 沒設定時沿用 StoreDashboard::pending（accept_orders 模組使用）
void setPendingOrdersProvider(std::function<std::vector<PendingOrder>()> provider);
// 後台「庫存不足」那一行的項目由 provider 即時提供，例如 "滷蛋 剩 3"；回傳空的就不顯示那一行。
// 沒設定時沿用 StoreDashboard::lowStock（menu 模組使用）
void setLowStockProvider(std::function<std::vector<std::string>()> provider);
// 前台首頁底列「🛒 N 件 $金額」：件數是各品項份數加總，total 是餐點小計（跟購物車頁「餐點小計」同一種算法）；
// 算不出金額時 total 是 nullopt，只顯示件數。件數 0 時顯示「購物車是空的」
struct CartSummary {
    int items = 0;
    std::optional<int> total = 0;
};
// 底列購物車由 provider 提供（每次畫前台首頁時呼叫，包含直接按 Enter 重新整理）；沒設定時沿用 HomeData::cartCount、cartTotal。
// cart 模組使用；傳空的 function 取消
void setCartSummaryProvider(std::function<CartSummary()> provider);
// 以下三個 provider 都在每次畫前台首頁時呼叫（包含直接按 Enter 重新整理），傳空的 function 取消。
// 「為你推薦」店家卡（最多顯示 3 張）；設定後 setRecommended 的資料不用，之後再呼叫 setRecommended 會取消 provider。menu 模組使用
void setRecommendedProvider(std::function<std::vector<StoreCard>()> provider);
// 「再點一次」（最多顯示 4 格）；回傳空的顯示「還沒有訂單」。沒設定時沿用 HomeData::history。customer_orders 模組使用
void setOrderAgainProvider(std::function<std::vector<PastOrder>()> provider);
// 左上「📍 位置」的名稱；回傳空字串或沒設定時沿用 HomeData::location。distance 模組使用
void setLocationProvider(std::function<std::string()> provider);

// 畫出畫面並登記每個號碼的動作（測試和預覽也用這兩個）
Block renderFrontend(Hotkeys& keys);
Block renderBackend(Hotkeys& keys);

// 最上層：先播開場動畫，再選擇前台或後台
void runApp(Io& io);
// 開場動畫：置中的「台大訂餐系統」方塊大字、副標「NTU Food Order」，整個畫面最多 16 行，
// 從淡灰漸層到深色，共約 3 秒，每格回左上角原地覆蓋，結束時清畫面；動畫關閉（setAnimationsEnabled(false)）時什麼都不輸出
void playSplash(std::ostream& out);
void runFrontend(Io& io);
void runBackend(Io& io);

}  // namespace ui

#endif
