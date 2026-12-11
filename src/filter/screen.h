#ifndef FILTER_SCREEN_H
#define FILTER_SCREEN_H

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "common/store.h"
#include "filter/filter.h"
#include "ui/widgets.h"

namespace filter {

// 把「篩選店家」功能（ui::Feature::Filter：首頁 🎯、分類圖示）接到介面上。main 一開始呼叫一次（要在 menu、review 之後）。
// 從分類圖示進來時，ui::selectedItem() 是分類名稱，會先選好那個種類；
// 選了店家用 ui::openFeature(io, ui::Feature::Menu, 店名) 開菜單
void registerFilterFeature();

// 選了一家店時要做的事：打開那家店的菜單。正式程式是 ui::openFeature(Menu)，測試換成記錄店名的假函式
using StoreOpener = std::function<void(ui::Io&, const std::string& storeName)>;

// 目前展開選項清單的條件；None 表示都收起來
enum class Panel { None, Category, Price, Rating, Area, Partner, Sort };

// 篩選頁現在的狀態
struct FilterState {
    Options options;
    Panel open = Panel::None;
    std::size_t page = 0;  // 從 0 開始；改條件時回到第 1 頁
};

// 篩選頁的畫面內容：條件按鈕（按了在下面展開這個條件的所有選項，直接選；再按一次收起）、
// 展開的選項清單、符合幾家、這一頁的店家（最多 search::PAGE_SIZE 家）、需要時的上一頁／下一頁按鈕。
// stores 是 describe() 的結果，areas 是可選的商圈
ui::Block renderFilter(ui::Hotkeys& keys, FilterState& state, const std::vector<StoreInfo>& stores,
                       const std::vector<std::string>& areas, const StoreOpener& openStore);
// 篩選頁：按號碼切換條件、選店家或換頁，0 返回。
// 每次重畫都重新查評分，看完菜單、寫完評論回來時是最新的
void runFilter(ui::Io& io, const std::vector<common::Store>& stores, const RatingLookup& ratingOf,
               const PartnerCheck& isPartner, const std::string& initialCategory, const StoreOpener& openStore);

}  // namespace filter

#endif
