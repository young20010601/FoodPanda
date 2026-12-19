#ifndef ORDER_NOTES_ORDER_NOTES_H
#define ORDER_NOTES_ORDER_NOTES_H

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "customer_orders/customer_orders.h"

namespace order_notes {

// 資料檔的預設位置：第一行「ORDER_NOTES|1」，之後每行「N|逐店訂單編號|備註」
inline const std::filesystem::path DEFAULT_PATH{"data/order_notes.txt"};

constexpr std::size_t MAX_CHARS = 50;  // 備註最多幾個字（UTF-8 字元，中文一個字算 1）

// 換掉資料檔位置（測試用暫存檔），一般不用呼叫
void setDataPath(const std::filesystem::path& path);
const std::filesystem::path& dataPath();

// 檢查顧客輸入的備註：去掉前後空白後回傳整理好的文字（空字串代表不寫備註）。
// 超過 MAX_CHARS 個字、含「|」、換行或其他控制字元時回傳 nullopt，原因寫進 error
std::optional<std::string> validate(const std::string& text, std::string& error);

// 存一筆逐店訂單的備註（先經過 validate），同一個編號再存一次會覆蓋；整理後是空字串就刪掉這筆備註。
// 上鎖 → 重讀 → 修改 → 原子寫入；資料檔格式錯誤時不覆蓋原檔，回傳 false
bool save(int storeOrderId, const std::string& text, std::string& error);

// 讀出全部備註（逐店訂單編號 → 備註）。檔案不存在時是空的；格式錯誤時回傳 nullopt，原因寫進 error
std::optional<std::map<int, std::string>> loadAll(std::string& error);

// 查一筆逐店訂單的備註；沒有備註或資料檔讀不到時回傳空字串
std::string noteOf(int storeOrderId);

// 資料檔不存在時建立只有標題的空檔（資料夾也會一起建）；已經存在就不動
bool ensureDataFile(std::string& error);

// 後台「📝 訂單備註」要列的一筆：顧客那筆交易、這家店的逐店訂單和備註
struct NoteEntry {
    const customer_orders::OrderRecord* order = nullptr;
    const customer_orders::StoreOrder* store = nullptr;
    std::string note;
};

// 這家店還沒完成（已付款待接、外送中）而且有備註的逐店訂單，新的（編號大的）排前面。
// 指標指向 orders 裡的資料，orders 重新讀檔或新增訂單後就不能再用
std::vector<NoteEntry> activeNotes(const customer_orders::OrderStore& orders, int storeId,
                                   const std::map<int, std::string>& notes);

}  // namespace order_notes

#endif
