#ifndef SEARCH_SCREEN_H
#define SEARCH_SCREEN_H

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "common/store.h"
#include "search/search.h"
#include "ui/widgets.h"

namespace search {

// 把「搜尋」功能（ui::Feature::Search，首頁按 3）接到介面上。main 一開始呼叫一次（要在 menu 之後）。
// 搜尋 menu::catalog() 的店家和餐點，選結果時用 ui::openFeature(io, ui::Feature::Menu, 店名) 開菜單
// 也會接上首頁的「💖 收藏店家」（見 search/favorites.h 的 registerFavoritesFeature）
void registerSearchFeature();

// 選了一筆結果時要做的事：打開那家店的菜單。正式程式是 ui::openFeature(Menu)，測試換成記錄店名的假函式
using StoreOpener = std::function<void(ui::Io&, const std::string& storeName)>;

// 搜尋頁現在的狀態
enum class Status {
    Idle,          // 剛進來，還沒搜尋
    EmptyKeyword,  // 輸入是空白
    NoResult,      // 找不到
    Found,         // 有結果
};
struct SearchState {
    std::string keyword;
    Status status = Status::Idle;
    std::vector<SearchResult> results;
    std::size_t page = 0;  // 從 0 開始
};

// 用輸入的文字搜尋並更新狀態（回到第 1 頁）
void applyKeyword(SearchState& state, const std::vector<common::Store>& stores, const std::string& text);
// 搜尋頁的畫面內容：搜尋框、狀態行、這一頁的結果（最多 PAGE_SIZE 筆）、需要時的上一頁／下一頁按鈕
ui::Block renderSearch(ui::Hotkeys& keys, SearchState& state, const StoreOpener& openStore);
// 搜尋頁：輸入文字就搜尋、輸入號碼選結果或換頁、0 返回
void runSearch(ui::Io& io, const std::vector<common::Store>& stores, const StoreOpener& openStore);

}  // namespace search

#endif
