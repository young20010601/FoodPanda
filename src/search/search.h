#ifndef SEARCH_SEARCH_H
#define SEARCH_SEARCH_H

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "common/store.h"

namespace search {

// 一頁最多顯示幾筆結果
constexpr std::size_t PAGE_SIZE = 10;

// 這筆結果為什麼被找到
enum class MatchKind {
    StoreName,      // 店名符合
    StoreCategory,  // 店名不符合，但店家種類符合（例如搜「便當」）
    StoreArea,      // 店名、種類都不符合，但商圈符合（例如搜「公館」）
    Item,           // 餐點名稱符合
};

// 一筆搜尋結果。存複製的值，不指向菜單資料，後台改菜單時不會出錯
struct SearchResult {
    MatchKind kind = MatchKind::StoreName;
    std::string storeName;
    std::string category;  // 店家種類
    std::string area;      // 店家商圈
    std::string itemName;  // kind 是 Item 時才有
    int price = 0;         // kind 是 Item 時才有（新台幣元）
    bool soldOut = false;  // kind 是 Item 時才有
};

// text 是否包含 keyword：中文用子字串比對，英文字母不分大小寫；keyword 是空字串時回傳 false
bool matches(std::string_view text, std::string_view keyword);

// 搜尋店家和餐點：keyword 先去掉前後空白，是空的就回傳空清單。
// 先列店家（店名、種類或商圈符合，同一家只列一次，依序以店名、種類、商圈標示），再列餐點（名稱符合），各自照 stores 的順序
std::vector<SearchResult> searchStores(const std::vector<common::Store>& stores, std::string_view keyword);

// 總頁數（一頁 PAGE_SIZE 筆），沒有結果也算 1 頁
std::size_t pageCount(std::size_t total);

}  // namespace search

#endif
