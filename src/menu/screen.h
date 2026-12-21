#ifndef MENU_SCREEN_H
#define MENU_SCREEN_H

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "menu/menu.h"
#include "ui/app.h"
#include "ui/widgets.h"

namespace menu {

// 讀入店家資料，並把「菜單」功能（ui::Feature::Menu）接到介面上。main 一開始呼叫一次。
// 首頁點店家卡片時 ui::selectedItem() 是店名：找得到就直接開菜單，找不到就先列出所有店家讓顧客挑。
void registerMenuFeature(const std::filesystem::path& path = DEFAULT_PATH);
// 全域的店家資料（registerMenuFeature 讀入的那一份），購物車、搜尋等模組可以用它查店家和餐點
StoreCatalog& catalog();

// 依種類列出所有店家，按號碼開啟菜單；notFound 不是空字串時，最上面提示找不到這家店
ui::Block renderStoreList(const StoreCatalog& data, ui::Hotkeys& keys, const std::string& notFound = "");
// 一家店的菜單；按餐點號碼會開啟購物車功能（ui::Feature::Cart），selectedItem() 是「店名｜餐點名稱」
ui::Block renderMenu(const common::Store& store, ui::Hotkeys& keys);

// 開啟菜單：storeName 找得到就顯示那家店的菜單，否則顯示店家列表
void runMenu(ui::Io& io, const StoreCatalog& data, const std::string& storeName);

// 首頁「為你推薦」的店家卡：便當、麵食、飲料各取編號最小的一家（registerMenuFeature 會放上首頁）。
// 還沒有評論功能，所以不顯示星等；送達時間、外送費、距離是依商圈估算的。
// 真正的推薦規則（優惠、地點近）由負責「推薦店家」的模組之後用 ui::setRecommended 換掉。
std::vector<ui::StoreCard> homeCards(const StoreCatalog& data);
// 首頁推薦卡的距離和送達時間改由 provider 提供（distance 模組用顧客位置算，跟距離頁同一個估算）；
// 回傳 nullopt 或沒設定時用商圈估算。只影響首頁推薦卡，homeCards 本身不變；傳空的 function 取消
struct HomeDistance {
    int meters = 0;
    int minutes = 0;  // 摩托車外送預估（含備餐）
};
void setHomeDistanceProvider(std::function<std::optional<HomeDistance>(const common::Store&)> provider);
// 任一家店的卡片，數字跟首頁推薦卡同一套算法（評分、外送費、距離、送達時間，有 provider 時套用）。
// 給「收藏店家」等需要跟首頁一致的畫面用
ui::StoreCard storeCard(const common::Store& store);

}  // namespace menu

#endif
