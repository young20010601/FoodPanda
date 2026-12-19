#ifndef CUSTOMER_CHAT_CUSTOMER_CHAT_H
#define CUSTOMER_CHAT_CUSTOMER_CHAT_H

#include <array>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "customer_orders/customer_orders.h"
#include "ui/widgets.h"

namespace customer_chat {

// 資料檔的預設位置：第一行「CUSTOMER_CHAT|1」，之後每行一則訊息
// 「M|訊息編號|逐店訂單編號|寄件方 C 或 S|時間|對方已讀 0 或 1|內容」
inline const std::filesystem::path DEFAULT_PATH{"data/customer_chat.txt"};

constexpr std::size_t MAX_CHARS = 100;   // 一則訊息最多幾個字（UTF-8 字元，中文一個字算 1）
constexpr std::size_t MAX_SHOWN = 15;    // 聊天室只顯示最新幾則
constexpr std::size_t BUBBLE_PERCENT = 60;  // 一則訊息最多佔畫面寬度的百分之幾，超過就換行

// 誰傳的（也用來表示「誰在看」）
enum class Sender {
    Customer,
    Store,
};

struct Message {
    int id = 0;
    int storeOrderId = 0;  // 聊天室：一筆逐店訂單一個聊天室
    Sender sender = Sender::Customer;
    std::string time;      // 台灣時間「YYYY-MM-DD HH:MM」
    bool readByOther = false;  // 收件方（不是寄件方的那一端）看過了沒
    std::string text;
};

// 一個聊天室：顧客那筆交易、這家店的逐店訂單、未讀數和最後一則訊息
struct Thread {
    const customer_orders::OrderRecord* order = nullptr;
    const customer_orders::StoreOrder* store = nullptr;
    int unread = 0;               // 看的人還沒讀的訊息數
    std::optional<Message> last;  // 沒有訊息時是空的
};

// 換掉資料檔位置（測試用暫存檔），一般不用呼叫
void setDataPath(const std::filesystem::path& path);
const std::filesystem::path& dataPath();

// 資料檔不存在時建立只有標題的空檔（資料夾也會一起建）；已經存在就不動
bool ensureDataFile(std::string& error);

// 檢查一則訊息：去掉前後空白後回傳。空白、超過 MAX_CHARS 個字、含「|」、換行或控制字元時回傳 nullopt，原因寫進 error
std::optional<std::string> validate(const std::string& text, std::string& error);

// 讀出全部訊息（舊到新）。檔案不存在時是空的；格式錯誤時回傳 nullopt，原因寫進 error
std::optional<std::vector<Message>> loadAll(std::string& error);

// 某個聊天室的全部訊息（舊到新）；讀檔失敗時是空的
std::vector<Message> messagesOf(const std::vector<Message>& messages, int storeOrderId);

// 這筆逐店訂單能不能傳訊息：待接單、外送中可以，已完成只能看
bool canSend(const customer_orders::StoreOrder& store);

// 店家傳訊息：訂單要是這家店的、還沒完成。成功後用 pickup::notify 通知顧客（🔔），通知失敗不影響訊息
bool sendFromStore(const customer_orders::OrderStore& orders, int storeOrderId, int storeId,
                   const std::string& text, std::string& error);
// 顧客傳訊息（給前台用）：訂單要是這位顧客的、還沒完成
bool sendFromCustomer(const customer_orders::OrderStore& orders, int storeOrderId, const std::string& studentId,
                      const std::string& text, std::string& error);
// 群發：這家店每筆待接單、外送中的訂單各寫一則、各發一次 🔔；回傳傳了幾筆，失敗回傳 nullopt
std::optional<int> broadcast(const customer_orders::OrderStore& orders, int storeId, const std::string& text,
                             std::string& error);
// 群發會傳給幾筆訂單
int activeOrderCount(const customer_orders::OrderStore& orders, int storeId);

// 把對方傳來的訊息標成已讀（有改才存檔）；訂單不是這家店／這位顧客的就不動
bool markReadByStore(const customer_orders::OrderStore& orders, int storeOrderId, int storeId, std::string& error);
bool markReadByCustomer(const customer_orders::OrderStore& orders, int storeOrderId, const std::string& studentId,
                        std::string& error);

// 未讀數（後台卡片、前台入口用）；讀檔失敗時回傳 0
int unreadForStore(const customer_orders::OrderStore& orders, int storeId);
int unreadForCustomer(const customer_orders::OrderStore& orders, const std::string& studentId);

// 聊天室清單：進行中的訂單全部列出，已完成的只列有訊息的；有未讀的排前面，其他依逐店訂單編號新到舊。
// 指標指向 orders 裡的資料，orders 重新讀檔或新增訂單後就不能再用
std::vector<Thread> threadsOfStore(const customer_orders::OrderStore& orders, int storeId,
                                   const std::vector<Message>& messages);
std::vector<Thread> threadsOfCustomer(const customer_orders::OrderStore& orders, const std::string& studentId,
                                      const std::vector<Message>& messages);

// 排好的聊天內容（最新 MAX_SHOWN 則）：viewer 自己傳的靠右、對方傳的靠左，對方傳來還沒讀的加「●」。
// width 是可用的顯示寬度（放進 ui::box 時用 box 寬度減 4）；沒有訊息時回傳空的
ui::Block threadLines(const std::vector<Message>& messages, int storeOrderId, Sender viewer, std::size_t width);

// 店家一鍵送出的範本：詢問備註、今日休息、餐點不供應
const std::array<std::string, 3>& templates();

}  // namespace customer_chat

#endif
