#include "filter/screen.h"

#include <algorithm>

#include "menu/menu.h"
#include "menu/screen.h"
#include "partners/partners.h"
#include "search/search.h"
#include "ui/features.h"

namespace filter {

namespace {

constexpr std::size_t SCREEN_WIDTH = 92;
constexpr std::size_t OPTION_WIDTH = 28;  // 條件按鈕一格的寬度，一行放三個
constexpr std::size_t NAME_WIDTH = 26;    // 店名那一欄

// 選項清單裡的下一個（最後一個的下一個回到第一個）
template <typename T>
T nextOf(const std::vector<T>& list, const T& current) {
    const auto it = std::find(list.begin(), list.end(), current);
    if (it == list.end() || it + 1 == list.end()) {
        return list.front();
    }
    return *(it + 1);
}

std::string categoryLabel(const std::string& category) {
    if (category.empty()) {
        return ui::t("全部", "All");
    }
    return ui::t(category, categoryEnglish(category));
}

std::string priceLabel(PriceRange price) {
    switch (price) {
        case PriceRange::Any:
            return ui::t("不限", "Any");
        case PriceRange::UpTo50:
            return ui::t("$50 以下", "Up to $50");
        case PriceRange::From51To100:
            return "$51～100";
        case PriceRange::Over100:
            return ui::t("$101 以上", "$101+");
    }
    return "";
}

std::string ratingLabel(MinRating rating) {
    switch (rating) {
        case MinRating::Any:
            return ui::t("不限", "Any");
        case MinRating::Three:
            return ui::t("3 星以上", "3★ & up");
        case MinRating::Four:
            return ui::t("4 星以上", "4★ & up");
        case MinRating::FourHalf:
            return ui::t("4.5 星以上", "4.5★ & up");
    }
    return "";
}

std::string sortLabel(SortOrder sort) {
    switch (sort) {
        case SortOrder::Default:
            return ui::t("預設", "Default");
        case SortOrder::RatingHigh:
            return ui::t("評分高→低", "Top rated");
        case SortOrder::PriceLow:
            return ui::t("價格低→高", "Cheapest");
    }
    return "";
}

// 一個條件按鈕：「號碼 名稱：目前的選項」，補到 OPTION_WIDTH 寬
std::string optionButton(ui::Hotkeys& keys, FilterState& state, const std::string& name, const std::string& value,
                         const std::function<void(Options&)>& change) {
    const std::string key = keys.add([&state, change](ui::Io&) {
        change(state.options);
        state.page = 0;
    });
    return ui::padRight(key + " " + name + "：" + ui::paint(value, ui::color::BOLD), OPTION_WIDTH);
}

// 評分文字：「★4.3（12 則）」，沒有評論是「尚無評論」
std::string ratingText(const StoreInfo& s) {
    if (s.reviewCount == 0) {
        return ui::t("尚無評論", "No reviews");
    }
    return "★" + std::to_string(s.rating10 / 10) + "." + std::to_string(s.rating10 % 10) + ui::t("（", " (") +
           std::to_string(s.reviewCount) + ui::t(" 則）", ")");
}

// 一家店的一行：號碼 + 🏪 + 店名 + 灰色的種類・商圈、價格、評分、合作店標示
std::string storeLine(const StoreInfo& s, const std::string& key) {
    std::string detail = categoryLabel(s.category) + "・" + s.area;
    detail += " · " + (s.minPrice >= 0 ? "$" + std::to_string(s.minPrice) + ui::t(" 起", "+") : ui::t("無餐點", "No items"));
    std::string line = key + " 🏪 " + ui::padRight(ui::fit(s.name, NAME_WIDTH), NAME_WIDTH) +
                       ui::paint(" · " + detail + " · ", ui::color::GRAY) +
                       ui::paint(ratingText(s), s.reviewCount > 0 ? ui::color::YELLOW : ui::color::GRAY);
    if (s.partner) {
        line += ui::paint(ui::t("　🤝 合作店 9 折", "  🤝 Partner 10% off"), ui::color::GREEN);
    }
    return line;
}

}  // namespace

ui::Block renderFilter(ui::Hotkeys& keys, FilterState& state, const std::vector<StoreInfo>& stores,
                       const std::vector<std::string>& areas, const StoreOpener& openStore) {
    std::vector<std::string> categoryList = {""};
    for (const std::string& c : menu::categories()) {
        categoryList.push_back(c);
    }
    std::vector<std::string> areaList = {""};
    areaList.insert(areaList.end(), areas.begin(), areas.end());
    const std::vector<PriceRange> priceList = {PriceRange::Any, PriceRange::UpTo50, PriceRange::From51To100,
                                               PriceRange::Over100};
    const std::vector<MinRating> ratingList = {MinRating::Any, MinRating::Three, MinRating::Four, MinRating::FourHalf};
    const std::vector<SortOrder> sortList = {SortOrder::Default, SortOrder::RatingHigh, SortOrder::PriceLow};
    const Options& o = state.options;

    std::string row1 = optionButton(keys, state, ui::t("種類", "Type"), categoryLabel(o.category),
                                    [categoryList](Options& op) { op.category = nextOf(categoryList, op.category); });
    row1 += optionButton(keys, state, ui::t("價格", "Price"), priceLabel(o.price),
                         [priceList](Options& op) { op.price = nextOf(priceList, op.price); });
    row1 += optionButton(keys, state, ui::t("評分", "Rating"), ratingLabel(o.rating),
                         [ratingList](Options& op) { op.rating = nextOf(ratingList, op.rating); });
    std::string row2 = optionButton(keys, state, ui::t("商圈", "Area"), o.area.empty() ? ui::t("全部", "All") : o.area,
                                    [areaList](Options& op) { op.area = nextOf(areaList, op.area); });
    row2 += optionButton(keys, state, ui::t("合作店", "Partner"),
                         o.partnersOnly ? ui::t("只看合作店", "Only") : ui::t("全部", "All"),
                         [](Options& op) { op.partnersOnly = !op.partnersOnly; });
    row2 += optionButton(keys, state, ui::t("排序", "Sort"), sortLabel(o.sort),
                         [sortList](Options& op) { op.sort = nextOf(sortList, op.sort); });
    const std::string clear = keys.add([&state](ui::Io&) {
                                  state.options = Options{};
                                  state.page = 0;
                              }) +
                              " " + ui::t("清除全部條件", "Clear all");

    ui::Block screen = ui::box({row1, row2, clear}, SCREEN_WIDTH, ui::color::LINE, ui::t(" 🎯 篩選條件 ", " 🎯 Filters "));
    screen.push_back(ui::paint(ui::t("按條件的號碼換下一個選項；價格看店裡最便宜的餐點",
                                     "Press a filter's number to change it; price is the cheapest dish"),
                               ui::color::GRAY));
    screen.push_back("");

    const std::vector<StoreInfo> results = apply(stores, state.options);
    if (results.empty()) {
        screen.push_back(ui::paint(ui::t("沒有符合條件的店家，換個條件試試看", "No stores match. Try other filters."),
                                   ui::color::YELLOW));
        return screen;
    }

    const std::size_t pages = search::pageCount(results.size());
    state.page = std::min(state.page, pages - 1);
    std::string status = ui::t("符合 ", "") + std::to_string(results.size()) + ui::t(" 家", " stores match");
    if (pages > 1) {
        status += ui::t("　第 ", "  page ") + std::to_string(state.page + 1) + "／" + std::to_string(pages) +
                  ui::t(" 頁", "");
    }
    screen.push_back(ui::paint(status, ui::color::BOLD));

    const std::size_t begin = state.page * search::PAGE_SIZE;
    const std::size_t end = std::min(begin + search::PAGE_SIZE, results.size());
    for (std::size_t i = begin; i < end; ++i) {
        const std::string storeName = results[i].name;
        const bool oneDigit = keys.nextNumber() < 10;  // 1～9 前面補一格，跟 10 對齊
        const std::string key = keys.add([&openStore, storeName](ui::Io& io) { openStore(io, storeName); });
        screen.push_back((oneDigit ? " " : "") + storeLine(results[i], key));
    }

    if (pages > 1) {
        std::string paging;
        if (state.page > 0) {
            paging += keys.add([&state](ui::Io&) { --state.page; }) + " " + ui::t("上一頁", "Prev page") + "    ";
        }
        if (state.page + 1 < pages) {
            paging += keys.add([&state](ui::Io&) { ++state.page; }) + " " + ui::t("下一頁", "Next page");
        }
        screen.push_back("");
        screen.push_back(paging);
    }
    return screen;
}

void runFilter(ui::Io& io, const std::vector<common::Store>& stores, const RatingLookup& ratingOf,
               const PartnerCheck& isPartner, const std::string& initialCategory, const StoreOpener& openStore) {
    FilterState state;
    state.options.category = initialCategory;
    const std::vector<std::string> areas = areasOf(stores);
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        return renderFilter(keys, state, describe(stores, ratingOf, isPartner), areas, openStore);
    });
}

void registerFilterFeature() {
    ui::registerFeature(ui::Feature::Filter, [](ui::Io& io) {
        runFilter(
            io, menu::catalog().stores(), [](int storeId) { return review::reviews().summary(storeId); },
            [](int storeId) { return partners::isPartnerStore(storeId); }, categoryFromItem(ui::selectedItem()),
            [](ui::Io& inner, const std::string& storeName) { ui::openFeature(inner, ui::Feature::Menu, storeName); });
    });
}

}  // namespace filter
