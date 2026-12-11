#include "filter/filter.h"

#include <algorithm>
#include <utility>

namespace filter {

namespace {

// 種類的中英文對照，跟首頁分類圖示（ui/app.cpp）的名稱一樣
const std::vector<std::pair<std::string, std::string>>& categoryNames() {
    static const std::vector<std::pair<std::string, std::string>> names = {
        {"便當", "Bento"}, {"麵食", "Noodles"}, {"速食", "Fast food"}, {"飲料", "Drinks"},
        {"輕食", "Salad"}, {"甜點", "Dessert"}, {"早餐", "Breakfast"}, {"火鍋", "Hot pot"},
    };
    return names;
}

bool priceMatches(int minPrice, PriceRange range) {
    switch (range) {
        case PriceRange::Any:
            return true;
        case PriceRange::UpTo50:
            return minPrice >= 0 && minPrice <= 50;
        case PriceRange::From51To100:
            return minPrice >= 51 && minPrice <= 100;
        case PriceRange::From101To200:
            return minPrice >= 101 && minPrice <= 200;
        case PriceRange::From201To300:
            return minPrice >= 201 && minPrice <= 300;
        case PriceRange::Over300:
            return minPrice >= 301;
    }
    return true;
}

// 最低評分換成「星等乘以 10」的門檻
int ratingThreshold(MinRating rating) {
    switch (rating) {
        case MinRating::Any:
            return 0;
        case MinRating::Three:
            return 30;
        case MinRating::Four:
            return 40;
        case MinRating::FourHalf:
            return 45;
    }
    return 0;
}

}  // namespace

int cheapestPrice(const common::Store& store) {
    int available = -1;
    int any = -1;
    for (const common::MenuItem& item : store.items) {
        if (any < 0 || item.price < any) {
            any = item.price;
        }
        if (item.stock != 0 && (available < 0 || item.price < available)) {
            available = item.price;
        }
    }
    return available >= 0 ? available : any;
}

std::vector<StoreInfo> describe(const std::vector<common::Store>& stores, const RatingLookup& ratingOf,
                                const PartnerCheck& isPartner) {
    std::vector<StoreInfo> infos;
    infos.reserve(stores.size());
    for (const common::Store& s : stores) {
        StoreInfo info;
        info.id = s.id;
        info.name = s.name;
        info.category = s.category;
        info.area = s.area;
        info.minPrice = cheapestPrice(s);
        if (ratingOf) {
            const review::Summary summary = ratingOf(s.id);
            info.rating10 = summary.average10;
            info.reviewCount = summary.count;
        }
        info.partner = isPartner && isPartner(s.id);
        infos.push_back(info);
    }
    return infos;
}

bool passes(const StoreInfo& store, const Options& options) {
    if (!options.category.empty() && store.category != options.category) {
        return false;
    }
    if (!options.area.empty() && store.area != options.area) {
        return false;
    }
    if (options.partnersOnly && !store.partner) {
        return false;
    }
    if (!priceMatches(store.minPrice, options.price)) {
        return false;
    }
    const int threshold = ratingThreshold(options.rating);
    // 有門檻時，沒有評論的店不算符合
    return threshold == 0 || (store.reviewCount > 0 && store.rating10 >= threshold);
}

std::vector<StoreInfo> apply(const std::vector<StoreInfo>& stores, const Options& options) {
    std::vector<StoreInfo> result;
    for (const StoreInfo& s : stores) {
        if (passes(s, options)) {
            result.push_back(s);
        }
    }
    switch (options.sort) {
        case SortOrder::Default:
            break;
        case SortOrder::RatingHigh:
            std::stable_sort(result.begin(), result.end(), [](const StoreInfo& a, const StoreInfo& b) {
                const bool aRated = a.reviewCount > 0;
                const bool bRated = b.reviewCount > 0;
                if (aRated != bRated) {
                    return aRated;  // 有評論的排前面
                }
                if (a.rating10 != b.rating10) {
                    return a.rating10 > b.rating10;
                }
                return a.reviewCount > b.reviewCount;  // 同分時評論多的在前
            });
            break;
        case SortOrder::PriceLow:
            std::stable_sort(result.begin(), result.end(), [](const StoreInfo& a, const StoreInfo& b) {
                if ((a.minPrice < 0) != (b.minPrice < 0)) {
                    return a.minPrice >= 0;  // 沒有餐點的排最後
                }
                return a.minPrice < b.minPrice;
            });
            break;
    }
    return result;
}

std::vector<std::string> areasOf(const std::vector<common::Store>& stores) {
    std::vector<std::string> areas;
    for (const common::Store& s : stores) {
        if (!s.area.empty() && std::find(areas.begin(), areas.end(), s.area) == areas.end()) {
            areas.push_back(s.area);
        }
    }
    return areas;
}

std::string categoryFromItem(const std::string& item) {
    for (const auto& [zh, en] : categoryNames()) {
        if (item == zh || item == en) {
            return zh;
        }
    }
    return "";
}

std::string categoryEnglish(const std::string& category) {
    for (const auto& [zh, en] : categoryNames()) {
        if (category == zh) {
            return en;
        }
    }
    return category;
}

}  // namespace filter
