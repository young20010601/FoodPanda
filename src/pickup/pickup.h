#ifndef PICKUP_PICKUP_H
#define PICKUP_PICKUP_H

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "schedule/schedule.h"

namespace pickup {

// 取餐通知資料檔的預設位置（相對於執行程式時所在的資料夾）
inline const std::filesystem::path DEFAULT_PATH = "data/pickups.txt";

constexpr std::size_t MAX_TEXT_BYTES = 120;          // 店名、訊息的長度上限（UTF-8 位元組，中文一個字 3）
constexpr std::size_t MAX_NOTICES_PER_USER = 30;     // 每個人最多留幾則，超過就刪掉最舊的
constexpr std::size_t SHOW_NOTICES = 10;             // 畫面上最多列出幾則

// 一則取餐通知，例如「椰林雞腿便當：餐點好了，請到櫃台取餐」
struct Notice {
    int id = 0;
    std::string studentId;
    schedule::Minutes time{};  // 通知的時間（台灣時間）
    std::string storeName;
    std::string message;
    bool read = false;  // 使用者打開過 🔔 就算看過
};

// 店名、訊息：不可空白、不可含 '|'（資料檔分隔符號）或控制字元（含換行）、不超過 MAX_TEXT_BYTES
bool isValidText(const std::string& text);

class NoticeStore {
public:
    // 讀入通知；檔案不存在時當作沒有通知（第一次存檔時才建立）。格式錯誤的行會略過，回傳略過的行數
    int load(const std::filesystem::path& path);
    // 寫回 load 時的檔案（原子寫入）；寫不進去回傳 false
    bool save() const;
    // 在鎖內重新讀檔（另一個視窗剛寫的通知）；搶不到鎖或讀不到時沿用手上的資料。顯示前呼叫
    void refresh();

    // 新增一則通知並存檔，回傳新的編號；學號、店名或訊息格式不對回傳 0，什麼都不改
    int notify(const std::string& studentId, const std::string& storeName, const std::string& message,
               schedule::Minutes time);
    // 某位使用者的通知，由新到舊
    std::vector<const Notice*> of(const std::string& studentId) const;
    // 某位使用者還沒看過的通知有幾則
    int unreadCount(const std::string& studentId) const;
    // 把某位使用者的通知都標成看過，有改就存檔
    void markAllRead(const std::string& studentId);

private:
    // 呼叫前要先拿到鎖：檔案內容跟上次讀到／寫出的不一樣才重新讀（一樣就不動，原本的指標不會失效）
    void reloadLocked();

    std::filesystem::path path_;
    mutable std::string snapshot_;
    std::vector<Notice> notices_;
    int nextId_ = 1;
};

// 全域的通知資料（registerPickupFeature 會先讀檔）
NoticeStore& notices();

// 給其他模組用：通知某位顧客取餐，時間用現在的台灣時間。成功回傳 true
// 例如店家在後台按「餐點完成」時呼叫 pickup::notify(訂單的學號, "椰林雞腿便當", "餐點好了，請到櫃台取餐");
bool notify(const std::string& studentId, const std::string& storeName, const std::string& message);

}  // namespace pickup

#endif
