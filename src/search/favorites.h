#ifndef SEARCH_FAVORITES_H
#define SEARCH_FAVORITES_H

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "ui/widgets.h"

namespace search {

// 收藏店家的資料檔：一行一筆「學號<TAB>店家編號」，例如「B12902001	3」
constexpr const char* FAVORITES_PATH = "data/favorites.txt";

enum class FavoriteResult {
    Done,             // 新增／移除成功
    AlreadyFavorite,  // 新增時已經收藏過
    NotFavorite,      // 移除時本來就沒收藏
    SaveFailed,       // 搶不到鎖、讀不到或寫不進檔案；資料沒變
};

// 每位顧客各自的收藏。檔案每一行原樣保留：格式不對的行不會因為存檔被刪掉，別人的收藏也不會動。
// 修改照 safe_file 的流程：上鎖 → 重讀 → 修改 → 原子寫入 → 解鎖，兩個視窗同時改也不會互蓋
class FavoriteStore {
public:
    explicit FavoriteStore(std::filesystem::path path = FAVORITES_PATH);

    // 重新讀檔（在鎖內）；檔案不存在當作沒有收藏。讀失敗回傳 false，記憶體裡的資料不動
    bool refresh();
    // 這位顧客收藏的店家編號，照加入順序、不重複（店家是否還存在由呼叫端判斷）
    std::vector<int> storesOf(const std::string& studentId) const;
    bool contains(const std::string& studentId, int storeId) const;
    FavoriteResult add(const std::string& studentId, int storeId);
    FavoriteResult remove(const std::string& studentId, int storeId);

private:
    bool reloadLocked();
    std::string serialize() const;

    std::filesystem::path path_;
    std::vector<std::string> lines_;  // 檔案裡的每一行（不含換行），包含格式不對的
};

// 程式共用的收藏資料（data/favorites.txt）
FavoriteStore& favorites();
// 測試用：換資料檔位置（清空記憶體裡的資料，下次進收藏畫面時讀檔），測完換回 FAVORITES_PATH
void setFavoritesPath(const std::filesystem::path& path);

// 選了收藏的店時要做的事：正式程式打開那家店的菜單，測試換成記錄店名的假函式
using FavoriteOpener = std::function<void(ui::Io&, const std::string& storeName)>;

// 收藏店家畫面：列出目前登入顧客收藏的店（店名、評分、外送費、距離跟首頁推薦卡一樣），
// 按號碼進菜單；可以用關鍵字搜尋新增、選號碼移除。沒登入時提示先登入
void runFavorites(ui::Io& io, const FavoriteOpener& openStore);

// 把首頁的「💖 收藏店家」（ui::Feature::Favorites）接上，並註冊重新讀檔；registerSearchFeature 會呼叫
void registerFavoritesFeature();

}  // namespace search

#endif
