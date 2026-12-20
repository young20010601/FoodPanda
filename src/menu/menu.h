#ifndef MENU_MENU_H
#define MENU_MENU_H

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "common/store.h"

namespace menu {

// 店家與菜單資料檔的預設位置（相對於執行程式時所在的資料夾）
inline const std::filesystem::path DEFAULT_PATH = "data/stores.txt";

constexpr std::size_t MAX_NAME_WIDTH = 20;  // 店名、餐點名稱的顯示寬度上限（中文一個字算 2）
constexpr int MAX_PRICE = 100000;

// 店家種類，順序跟首頁的分類圖示一樣
const std::vector<std::string>& categories();
bool isValidCategory(const std::string& category);
// 店名、餐點名稱、商圈：不可空白、不可含 '|'（資料檔分隔符號）或控制字元、顯示寬度不超過 MAX_NAME_WIDTH
bool isValidName(const std::string& name);

// 程式內建的預設店家（台大周邊 50 家餐廳，價格為示範用）
const std::vector<common::Store>& defaultStores();
// 預設店家表的指紋（16 位十六進位）。表裡任何店名、餐點、價格改了，指紋就會變；
// 資料檔第一行會記下建立或同步時的指紋，讀檔時發現不一樣就自動同步預設店家
std::string defaultsFingerprint();

// 修改菜單的結果
enum class EditResult {
    Ok,
    NoSuchStore,    // 店家編號不存在
    NoSuchItem,     // 餐點編號不存在
    BadName,        // 名稱空白、含 '|' 或太長（見 isValidName）
    BadPrice,       // 價格不是 1～MAX_PRICE
    BadStock,       // 庫存小於 -1
    DuplicateName,  // 同一家店已經有同名的餐點
    Full,           // 這家店的餐點編號用完了（最多 MAX_ITEMS_PER_STORE 道）
    BadSalePrice,   // 特價不是 1～原價減 1
    Busy,           // 另一個視窗正在存菜單，搶不到鎖；什麼都沒改
    OutOfStock,     // 結帳扣庫存時有餐點已下架或剩下的份數不夠；什麼都沒改
};
// 給畫面顯示的說明（中英文跟著介面語言）
std::string editMessage(EditResult result);

// 後台「庫存不足」：庫存 0～LOW_STOCK_LIMIT 份（不限量 -1 不算）的餐點，依菜單順序最多列 MAX_LOW_STOCK_SHOWN 項，
// 例如 {"滷蛋 剩 3", "雞腿 售完", "白飯 剩 1", "…等 2 項"}；沒有就回傳空的。文字跟著介面語言
constexpr int LOW_STOCK_LIMIT = 5;
constexpr std::size_t MAX_LOW_STOCK_SHOWN = 3;
std::vector<std::string> lowStockLabels(const common::Store& store);

constexpr int MAX_ITEMS_PER_STORE = 99;  // 餐點編號是店家編號 × 100 + 序號，序號最多到 99

class StoreCatalog {
public:
    // 從檔案讀入所有店家和餐點。檔案不存在時用 defaultStores() 建立預設檔案。
    // defaultStores() 之後新增的店家（排在表的後面）會自動補進檔案。
    // 檔案記錄的指紋跟 defaultsFingerprint() 不同時（有人改了預設店家），已匯入的預設店家會更新成最新的預設資料；
    // 被刪掉的店不會補回來，不是預設的店（例如後台新增的）不會動。
    // 格式錯誤的行會略過；回傳略過的行數。
    int load(const std::filesystem::path& path);
    // 寫回 load 時的檔案（原子寫入）；寫不進去回傳 false
    bool save() const;
    // 在鎖內重新讀檔（另一個後台視窗剛改的菜單）；搶不到鎖或讀不到時沿用手上的資料。
    // 檔案有被改過時，之前拿到的 Store、MenuItem 指標會失效，所以只在首頁重畫前呼叫。有重新讀回傳 true
    bool refresh();

    const std::vector<common::Store>& stores() const { return stores_; }
    // 找不到回傳 nullptr
    const common::Store* findStore(const std::string& name) const;
    const common::Store* findStore(int id) const;
    // 某個種類的店家，依編號順序
    std::vector<const common::Store*> storesIn(const std::string& category) const;
    // 用餐點編號找餐點；找不到回傳 nullptr
    const common::MenuItem* findItem(int itemId) const;

    // ── 修改菜單（給後台「菜單與庫存」用）──
    // 每個修改都先上鎖、重新讀檔再改（另一個後台視窗剛改的不會被蓋掉），成功時立刻存檔，前台下次畫首頁就讀得到；
    // 失敗時什麼都不改，回傳原因（可以用 editMessage 顯示）。重新讀檔後之前拿到的指標可能失效，要用編號重新找。
    // 改過的店會記成「店家改過」，之後預設店家自動同步時不會被蓋回預設值。
    // 新增餐點：名稱同一家店裡不能重複；新餐點排在那家店的最後面，編號自動給（店家編號 × 100 + 序號）
    EditResult addItem(int storeId, const std::string& name, int price, int stock = -1);
    EditResult renameItem(int itemId, const std::string& name);
    // 改價格；正在特價的餐點會一起取消特價，price 就是新的原價
    EditResult setPrice(int itemId, int price);
    // 設定特價：餐點的 price 直接變成特價（購物車、訂單自動用特價計算），原價另外記住給畫面顯示。
    // 特價要是 1～原價減 1；已經在特價時再設定，原價不變
    EditResult setSalePrice(int itemId, int salePrice);
    // 取消特價，price 改回原價；沒在特價就什麼都不做，回傳 Ok
    EditResult clearSale(int itemId);
    // 特價中的餐點回傳原價；沒在特價回傳空值
    std::optional<int> originalPrice(int itemId) const;
    // stock：-1 不限量、0 售完、正數是剩幾份
    EditResult setStock(int itemId, int stock);
    // 結帳用：上鎖重讀後一次扣掉多道餐點的庫存（餐點編號, 份數），不限量的餐點不扣。
    // 任何一道已下架或份數不夠就整批不扣，回傳 OutOfStock。份數傳負數是把庫存加回去（付款失敗時用），已下架的略過
    EditResult takeStock(const std::vector<std::pair<int, int>>& items);
    EditResult removeItem(int itemId);
    // 這家店是不是在後台改過（改過的店不會被預設店家自動同步蓋掉）
    bool isEdited(int storeId) const;

private:
    // 呼叫前要先拿到鎖：檔案內容跟上次讀到／寫出的不一樣才重新讀（一樣就不動，原本的指標不會失效）
    bool reloadLocked();
    // 把 defaultStores() 裡第 importedDefaults_ 家以後的店家補進來；回傳補了幾家
    int addNewDefaults();
    // 把檔案裡已匯入、而且沒在後台改過的預設店家（前 importedDefaults_ 家）換成最新的預設資料；回傳換了幾家
    int syncDefaults();
    // 找到餐點所在的店家和位置；找不到回傳 nullptr
    common::Store* storeOfItem(int itemId, std::size_t& index);
    // 修改成功後呼叫：記下這家店改過，並存檔
    EditResult markEdited(int storeId);

    std::filesystem::path path_;
    mutable std::string snapshot_;
    std::vector<common::Store> stores_;
    std::size_t importedDefaults_ = 0;  // 已經匯入過 defaultStores() 的前幾家，存在資料檔第一行
    std::set<int> edited_;              // 在後台改過的店家編號，存在資料檔的 E 行
    std::map<int, int> originalPrices_; // 特價中的餐點編號 → 原價，存在資料檔的 D 行
};

}  // namespace menu

#endif
