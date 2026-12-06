#ifndef MENU_SCREEN_H
#define MENU_SCREEN_H

#include <filesystem>
#include <string>

#include "menu/menu.h"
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

}  // namespace menu

#endif
