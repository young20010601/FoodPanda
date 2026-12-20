#ifndef SCHEDULE_SCHEDULE_H
#define SCHEDULE_SCHEDULE_H

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "common/store.h"

namespace schedule {

// 預約資料檔的預設位置（相對於執行程式時所在的資料夾）
inline const std::filesystem::path DEFAULT_PATH = "data/schedules.txt";

constexpr int MIN_LEAD_MINUTES = 30;   // 預約時間至少要在 30 分鐘後，讓店家有時間備餐
constexpr int DAYS_TO_CHOOSE = 7;      // 可以選今天起 7 天內（今天到第 6 天後）
constexpr int MAX_QUANTITY = 20;       // 同一道餐點最多 20 份
constexpr std::size_t MAX_LINES = 10;  // 一筆預約最多 10 種餐點

// 台灣時間（UTC+8，台灣沒有日光節約時間）的「牆上時間」，精確到分鐘
using Minutes = std::chrono::local_time<std::chrono::minutes>;

// 現在的台灣時間
Minutes nowTaipei();
// "2026-12-08 12:00"
std::string formatTime(Minutes time);
// 解析 formatTime 的格式；格式不對或日期不存在（例如 2 月 30 日）回傳 nullopt
std::optional<Minutes> parseTime(const std::string& text);
// 解析「12:00」「9:30」這種時刻（冒號可以是全形「：」），回傳當天第幾分鐘；不合法回傳 nullopt
std::optional<int> parseClock(const std::string& text);
// 檢查預約時間：至少 MIN_LEAD_MINUTES 分鐘後、在可選的 7 天內。通過回傳空字串，否則回傳錯誤訊息
std::string checkTime(Minutes time, Minutes now);

// 預約裡的一種餐點
struct Line {
    int itemId = 0;
    int quantity = 0;
    int unitPrice = 0;  // 付款時的單價（含特價）；0 表示付款功能上線前的舊預約，顯示時查目前菜單
    std::string name{};  // 付款時的餐點名稱（舊預約是空字串）
};

// 一筆預約。只記店家和餐點的編號，顯示時再到 menu 查最新的店名、餐點名稱和價格
struct Reservation {
    int id = 0;
    std::string studentId;
    Minutes time{};
    int storeId = 0;
    std::vector<Line> lines;
    // ── 付款明細（預約時用信用卡付款，算法跟購物車結帳一樣；時間到了照這些數字送出訂單）──
    int paid = 0;             // 實付金額 = 餐點小計 - 餐點折扣 + 應付運費 + 小費；0 表示付款功能上線前的舊預約，沒有付款
    int itemSubtotal = 0;     // 餐點小計
    int deliveryFee = 0;      // 運費原價
    int deliveryPayable = 0;  // 實際要付的運費（滿額免運時是 0）
    int itemDiscount = 0;     // 餐點折扣（例如合作店 9 折）
    int tip = 0;              // 小費（付款前顧客自己選，0 表示不給）
    std::string storeName{};  // 付款時的店名
    std::string note{};       // 給店家的備註（order_notes::validate 檢查過；空字串是沒寫），送出成訂單時存進 order_notes
};

// 依目前菜單算總價；找不到的餐點（已下架）不算錢。store 是 nullptr 時回傳 0
int totalPrice(const Reservation& reservation, const common::Store* store);

class ScheduleStore {
public:
    // 讀入預約；檔案不存在時當作沒有預約（第一次存檔時才建立）。格式錯誤的行會略過，回傳略過的行數
    int load(const std::filesystem::path& path);
    // 寫回 load 時的檔案（原子寫入）；寫不進去回傳 false
    bool save() const;
    // 在鎖內重新讀檔（另一個視窗剛存的預約）；搶不到鎖時沿用手上的資料。顯示前呼叫
    void refresh();

    // 新增一筆預約（上鎖、重新讀檔後才給編號），並存檔；回傳新的編號
    int add(Reservation reservation);
    // 刪除一筆預約並存檔；找不到回傳 false
    bool remove(int id);
    // 上鎖、重新讀檔後，把所有人已到時間、已付款的預約依時間由早到晚交給 submit，送出成功的刪掉並存檔，
    // 回傳送出幾筆。整段都在鎖內：兩個程式同時啟動也不會把同一筆預約送出兩次。搶不到鎖時這次不送，回傳 0
    int takeDuePaid(Minutes now, const std::function<bool(const Reservation&)>& submit);

    // 某位使用者的預約，依時間由早到晚
    std::vector<const Reservation*> of(const std::string& studentId) const;
    // 找不到回傳 nullptr
    const Reservation* find(int id) const;
    // 某位使用者已經到時間的預約有幾筆（首頁 🔔 顯示用）
    int dueCount(const std::string& studentId, Minutes now) const;
    // 所有人已經到時間、而且已付款的預約（要自動送出訂單的），依時間由早到晚
    std::vector<const Reservation*> duePaid(Minutes now) const;

private:
    // 呼叫前要先拿到鎖：檔案內容跟上次讀到／寫出的不一樣才重新讀（一樣就不動，原本的指標不會失效）
    void reloadLocked();

    std::filesystem::path path_;
    mutable std::string snapshot_;
    std::vector<Reservation> reservations_;
    int nextId_ = 1;
};

}  // namespace schedule

#endif
