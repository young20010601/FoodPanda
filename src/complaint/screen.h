#ifndef COMPLAINT_SCREEN_H
#define COMPLAINT_SCREEN_H

#include <cstddef>
#include <filesystem>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "complaint/complaint.h"
#include "menu/menu.h"
#include "schedule/screen.h"
#include "ui/widgets.h"

namespace complaint {

// ── 給訂單模組接上：客訴改成「從我的訂單選」──

// 一筆可以客訴的訂單（訂單模組把自己的訂單轉成這個格式）
struct OrderChoice {
    int orderId = 0;        // 訂單編號，要大於 0、不重複
    int storeId = 0;        // menu::catalog() 的店家編號，後台用它找到自己店的客訴
    std::string storeName;  // 畫面顯示用
    std::string time;       // 下單時間，例如 "2026-12-09 12:05"
    std::string items;      // 餐點摘要，例如 "雞腿便當×2、滷蛋×1"
    int total = 0;          // 訂單金額（新台幣元），畫面顯示用；沒給 refundLimit 時也是申請退款的上限
    int refundLimit = std::numeric_limits<int>::max();  // 申請退款的上限，例如只退餐點、不退運費和小費
};
// 給學號，回傳這位顧客的訂單（由新到舊，畫面只列前 10 筆）
using OrderSource = std::function<std::vector<OrderChoice>(const std::string& studentId)>;

// 訂單模組在自己的 register 函式裡呼叫一次，客訴第 1 步就會變成「選我的訂單」，
// 店家跟著訂單、退款上限改成訂單金額、同一筆訂單只能客訴一次。
// 沒有呼叫（或傳空的 function）時，客訴照舊是「選種類 → 選店家」。
void setOrderSource(OrderSource source);

// 把一段文字依顯示寬度切成好幾行（中文一個字算 2 格），詳細頁顯示長說明用
std::vector<std::string> wrapText(const std::string& text, std::size_t width);

// 前台「📢 客訴」：沒登入時請使用者先登入；登入後可以對店家送出客訴、查看自己的客訴和店家回覆
void runComplaint(ui::Io& io, ComplaintStore& store, const menu::StoreCatalog& catalog, const schedule::Clock& clock);

// main 一開始呼叫一次（要在 menu::registerMenuFeature 之後）：讀入客訴、接上前台「📢 客訴」。
// 後台「💵 客訴退款」由負責後台的組員用 complaints() 的 ofStore、pendingCount、resolve 接
void registerComplaintFeature(const std::filesystem::path& path = DEFAULT_PATH);

}  // namespace complaint

#endif
