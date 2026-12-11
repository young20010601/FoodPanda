#ifndef FILTER_FILTER_H
#define FILTER_FILTER_H

#include <functional>
#include <string>
#include <vector>

#include "common/store.h"
#include "review/review.h"

namespace filter {

// 價格範圍：看店裡最便宜的餐點（「$X 起」）
enum class PriceRange {
    Any,          // 不限
    UpTo50,       // $50 以下
    From51To100,  // $51～100
    From101To200, // $101～200
    From201To300, // $201～300
    Over300,      // $301 以上（目前預設店家沒有，留給之後新增的高價店）
};

// 最低評分
enum class MinRating {
    Any,       // 不限（沒有評論的店也列出）
    Three,     // 3 星以上
    Four,      // 4 星以上
    FourHalf,  // 4.5 星以上
};

// 結果排序
enum class SortOrder {
    Default,     // 照店家編號（跟首頁、菜單一樣的順序）
    RatingHigh,  // 評分高到低，沒有評論的排最後
    PriceLow,    // 價格低到高（最便宜的餐點）
};

// 篩選條件；字串空白表示「全部」
struct Options {
    std::string category;  // 店家種類（中文，例如「便當」）
    PriceRange price = PriceRange::Any;
    MinRating rating = MinRating::Any;
    std::string area;  // 商圈（例如「公館」）
    bool partnersOnly = false;  // 只看合作店家（學生 9 折）
    SortOrder sort = SortOrder::Default;
};

// 一家店篩選時需要的資料（複製的值，不指向菜單資料）
struct StoreInfo {
    int id = 0;
    std::string name;
    std::string category;
    std::string area;
    int minPrice = -1;     // 最便宜的餐點價格（售完的不算；全部售完時看全部餐點）；沒有餐點是 -1
    int rating10 = 0;      // 平均星等乘以 10，例如 43 代表 4.3；沒有評論是 0
    int reviewCount = 0;
    bool partner = false;
};

// 查某家店的評分（正式程式用 review::reviews().summary）
using RatingLookup = std::function<review::Summary(int storeId)>;
// 查某家店是不是合作店家（正式程式用 partners::isPartnerStore）
using PartnerCheck = std::function<bool(int storeId)>;

// 最便宜的餐點價格：售完（stock 為 0）的不算；全部售完時看全部餐點；沒有餐點回傳 -1
int cheapestPrice(const common::Store& store);
// 把店家整理成篩選用的資料，順序跟 stores 一樣
std::vector<StoreInfo> describe(const std::vector<common::Store>& stores, const RatingLookup& ratingOf,
                                const PartnerCheck& isPartner);
// 這家店符不符合全部條件
bool passes(const StoreInfo& store, const Options& options);
// 篩選並排序；同分時維持原本（店家編號）的順序
std::vector<StoreInfo> apply(const std::vector<StoreInfo>& stores, const Options& options);

// 店家出現過的商圈，照第一次出現的順序，不重複
std::vector<std::string> areasOf(const std::vector<common::Store>& stores);
// 首頁分類圖示傳來的名稱（中文「便當」或英文「Bento」）換成中文種類；認不得回傳空字串（全部）
std::string categoryFromItem(const std::string& item);
// 種類的英文名稱（英文介面用）；認不得原樣回傳
std::string categoryEnglish(const std::string& category);

}  // namespace filter

#endif
