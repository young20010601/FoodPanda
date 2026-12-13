#include "filter/screen.h"

#include <algorithm>

#include "menu/menu.h"
#include "menu/screen.h"
#include "partners/partners.h"
#include "search/search.h"
#include "ui/features.h"

namespace filter {

namespace {

constexpr std::size_t OPTIONS_PER_ROW = 3;
constexpr std::size_t CHOICES_PER_ROW = 5;

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }

// 條件按鈕一格的寬度：框內平分成一行三個
std::size_t optionWidth() { return (boxWidth() - 4) / OPTIONS_PER_ROW; }

// 展開清單裡一個選項的寬度：框內平分成一行五個（畫面 92 格時是 17）
std::size_t choiceWidth() { return (boxWidth() - 4) / CHOICES_PER_ROW; }

// 店名那一欄：畫面 92 格時 26 格，畫面變寬時多出來的寬度都給店名
std::size_t nameWidth() { return 26 + boxWidth() - std::min(boxWidth(), ui::LEGACY_WIDTH); }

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
        case PriceRange::From101To200:
            return "$101～200";
        case PriceRange::From201To300:
            return "$201～300";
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

std::string panelName(Panel panel) {
    switch (panel) {
        case Panel::None:
            return "";
        case Panel::Category:
            return ui::t("種類", "Type");
        case Panel::Price:
            return ui::t("價格", "Price");
        case Panel::Rating:
            return ui::t("評分", "Rating");
        case Panel::Area:
            return ui::t("商圈", "Area");
        case Panel::Partner:
            return ui::t("合作店", "Partner");
        case Panel::Sort:
            return ui::t("排序", "Sort");
    }
    return "";
}

// 展開清單裡的一個選項：顯示文字、是不是目前選的、選了要怎麼改條件
struct Choice {
    std::string label;
    bool current = false;
    std::function<void(Options&)> apply;
};

// 某個條件的所有選項
std::vector<Choice> choicesFor(Panel panel, const Options& o, const std::vector<std::string>& areas) {
    std::vector<Choice> list;
    switch (panel) {
        case Panel::None:
            break;
        case Panel::Category: {
            std::vector<std::string> all = {""};
            all.insert(all.end(), menu::categories().begin(), menu::categories().end());
            for (const std::string& c : all) {
                list.push_back({categoryLabel(c), o.category == c, [c](Options& op) { op.category = c; }});
            }
            break;
        }
        case Panel::Price:
            for (PriceRange p : {PriceRange::Any, PriceRange::UpTo50, PriceRange::From51To100, PriceRange::From101To200,
                                 PriceRange::From201To300}) {
                list.push_back({priceLabel(p), o.price == p, [p](Options& op) { op.price = p; }});
            }
            break;
        case Panel::Rating:
            for (MinRating r : {MinRating::Any, MinRating::Three, MinRating::Four, MinRating::FourHalf}) {
                list.push_back({ratingLabel(r), o.rating == r, [r](Options& op) { op.rating = r; }});
            }
            break;
        case Panel::Area: {
            list.push_back({ui::t("全部", "All"), o.area.empty(), [](Options& op) { op.area.clear(); }});
            for (const std::string& a : areas) {
                list.push_back({a, o.area == a, [a](Options& op) { op.area = a; }});
            }
            break;
        }
        case Panel::Partner:
            list.push_back({ui::t("全部", "All"), !o.partnersOnly, [](Options& op) { op.partnersOnly = false; }});
            list.push_back({ui::t("只看合作店", "Only"), o.partnersOnly, [](Options& op) { op.partnersOnly = true; }});
            break;
        case Panel::Sort:
            for (SortOrder s : {SortOrder::Default, SortOrder::RatingHigh, SortOrder::PriceLow}) {
                list.push_back({sortLabel(s), o.sort == s, [s](Options& op) { op.sort = s; }});
            }
            break;
    }
    return list;
}

// 一個條件按鈕：「號碼 名稱：目前的選項 ▾」，補到 optionWidth() 寬。
// 按了展開這個條件的選項清單；已經展開的再按一次收起來
std::string panelButton(ui::Hotkeys& keys, FilterState& state, Panel panel, const std::string& value) {
    const std::string key = keys.add([&state, panel](ui::Io&) {
        state.open = state.open == panel ? Panel::None : panel;
    });
    const std::string arrow = state.open == panel ? " ▴" : " ▾";
    return ui::padRight(key + " " + panelName(panel) + "：" + ui::paint(value, ui::color::BOLD) + arrow, optionWidth());
}

// 展開的選項清單：一行 CHOICES_PER_ROW 個，目前選的打勾；選了就套用、回到第 1 頁、收起清單
ui::Block choicePanel(ui::Hotkeys& keys, FilterState& state, const std::vector<std::string>& areas) {
    ui::Block lines;
    std::string row;
    std::size_t count = 0;
    for (const Choice& c : choicesFor(state.open, state.options, areas)) {
        const std::string key = keys.add([&state, apply = c.apply](ui::Io&) {
            apply(state.options);
            state.page = 0;
            state.open = Panel::None;
        });
        const std::string label = c.current ? ui::paint("✓" + c.label, ui::color::GREEN) : c.label;
        row += ui::padRight(key + " " + label, choiceWidth());
        if (++count % CHOICES_PER_ROW == 0) {
            lines.push_back(row);
            row.clear();
        }
    }
    if (!row.empty()) {
        lines.push_back(row);
    }
    return ui::box(lines, boxWidth(), ui::color::KEY, ui::t(" 選擇", " Choose ") + panelName(state.open) + " ");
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
    std::string line = key + " 🏪 " + ui::padRight(ui::fit(s.name, nameWidth()), nameWidth()) +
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
    const Options& o = state.options;
    // 號碼要照畫面順序登記，所以每個 keys.add 分開寫
    std::string row1 = panelButton(keys, state, Panel::Category, categoryLabel(o.category));
    row1 += panelButton(keys, state, Panel::Price, priceLabel(o.price));
    row1 += panelButton(keys, state, Panel::Rating, ratingLabel(o.rating));
    std::string row2 = panelButton(keys, state, Panel::Area, o.area.empty() ? ui::t("全部", "All") : o.area);
    row2 += panelButton(keys, state, Panel::Partner, o.partnersOnly ? ui::t("只看合作店", "Only") : ui::t("全部", "All"));
    row2 += panelButton(keys, state, Panel::Sort, sortLabel(o.sort));
    const std::string clear = keys.add([&state](ui::Io&) {
                                  state.options = Options{};
                                  state.open = Panel::None;
                                  state.page = 0;
                              }) +
                              " " + ui::t("清除全部條件", "Clear all");

    ui::Block screen = ui::box({row1, row2, clear}, boxWidth(), ui::color::LINE, ui::t(" 🎯 篩選條件 ", " 🎯 Filters "));
    if (state.open != Panel::None) {
        const ui::Block panel = choicePanel(keys, state, areas);
        screen.insert(screen.end(), panel.begin(), panel.end());
    } else {
        screen.push_back(ui::paint(ui::t("按條件的號碼列出選項直接選；價格看店裡最便宜的餐點",
                                         "Press a filter's number to list its options; price is the cheapest dish"),
                                   ui::color::GRAY));
    }
    screen.push_back("");

    // 寫明 filter::，避免參數是 std::vector 時也找到 std::apply（MinGW 的標頭會因此編譯失敗）
    const std::vector<StoreInfo> results = filter::apply(stores, state.options);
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
