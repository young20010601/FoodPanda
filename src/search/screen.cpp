#include "search/screen.h"

#include <algorithm>

#include "menu/screen.h"
#include "search/favorites.h"
#include "ui/features.h"

namespace search {

namespace {

// 一筆結果的一行：號碼（最多 2 位數）+ 圖示 + 名稱 + 「 · 」+ 灰色說明，共 2 + 1 + 2 + 1 + 名稱 + 3 + 說明 格。
// 名稱和說明平分剩下的寬度（名稱 3 份、說明 2 份），跟著畫面寬度拉滿
constexpr std::size_t FIXED_WIDTH = 9;

// 灰色說明（種類、所屬店家）那一欄的寬度
std::size_t detailWidth() { return (ui::screenWidth() - FIXED_WIDTH) * 2 / 5; }

// 店名／餐點名稱那一欄的寬度
std::size_t mainWidth() { return ui::screenWidth() - FIXED_WIDTH - detailWidth(); }

std::string resultLine(const SearchResult& r, const std::string& key) {
    std::string icon = "🏪";
    std::string main = r.storeName;
    std::string detail;
    switch (r.kind) {
        case MatchKind::StoreName:
            detail = r.category + "・" + r.area;
            break;
        case MatchKind::StoreCategory:
            detail = ui::t("種類符合：", "Category: ") + r.category;
            break;
        case MatchKind::StoreArea:
            detail = ui::t("商圈符合：", "Area: ") + r.area;
            break;
        case MatchKind::Item:
            icon = "🍴";
            main = r.itemName + " $" + std::to_string(r.price) + (r.soldOut ? ui::t("（售完）", " (sold out)") : "");
            detail = r.storeName;
            break;
    }
    return key + " " + icon + " " + ui::padRight(ui::fit(main, mainWidth()), mainWidth()) +
           ui::paint(" · " + ui::fit(detail, detailWidth()), ui::color::GRAY);
}

std::string statusLine(const SearchState& state) {
    switch (state.status) {
        case Status::Idle:
            return ui::paint(ui::t("輸入店名、餐點、種類或商圈後按 Enter，例如：雞腿、拉麵、便當、公館",
                                   "Type a store, dish, category or area and press Enter, e.g. 拉麵"),
                             ui::color::GRAY);
        case Status::EmptyKeyword:
            return ui::paint(ui::t("請輸入關鍵字", "Please enter a keyword"), ui::color::RED);
        case Status::NoResult:
            return ui::paint(ui::t("找不到相關的餐廳或餐點", "No matching restaurants or dishes"), ui::color::YELLOW);
        case Status::Found: {
            const std::size_t pages = pageCount(state.results.size());
            std::string text = ui::t("找到 ", "Found ") + std::to_string(state.results.size()) + ui::t(" 筆", " results");
            if (pages > 1) {
                text += ui::t("　第 ", "  page ") + std::to_string(state.page + 1) + "／" + std::to_string(pages) +
                        ui::t(" 頁", "");
            }
            return ui::paint(text, ui::color::BOLD);
        }
    }
    return "";
}

}  // namespace

void applyKeyword(SearchState& state, const std::vector<common::Store>& stores, const std::string& text) {
    state.keyword = text;
    state.page = 0;
    state.results = searchStores(stores, text);
    if (text.find_first_not_of(" \t") == std::string::npos) {
        state.status = Status::EmptyKeyword;
    } else {
        state.status = state.results.empty() ? Status::NoResult : Status::Found;
    }
}

ui::Block renderSearch(ui::Hotkeys& keys, SearchState& state, const StoreOpener& openStore) {
    const std::string box = state.keyword.empty()
                                ? ui::paint(ui::t("搜尋店家、餐點…", "Search stores or dishes..."), ui::color::GRAY)
                                : ui::paint(ui::fit(state.keyword, ui::screenWidth() - 8), ui::color::BOLD);
    ui::Block screen = ui::box({"🔍 " + box}, ui::screenWidth(), ui::color::LINE);  // 搜尋框跟畫面一樣寬
    screen.push_back("");
    screen.push_back(statusLine(state));
    if (state.status != Status::Found) {
        return screen;
    }

    screen.push_back("");
    const std::size_t pages = pageCount(state.results.size());
    state.page = std::min(state.page, pages - 1);
    const std::size_t begin = state.page * PAGE_SIZE;
    const std::size_t end = std::min(begin + PAGE_SIZE, state.results.size());
    for (std::size_t i = begin; i < end; ++i) {
        const std::string storeName = state.results[i].storeName;
        const bool oneDigit = keys.nextNumber() < 10;  // 1～9 前面補一格，跟 10 對齊
        const std::string key = keys.add([&openStore, storeName](ui::Io& io) { openStore(io, storeName); });
        screen.push_back((oneDigit ? " " : "") + resultLine(state.results[i], key));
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

void runSearch(ui::Io& io, const std::vector<common::Store>& stores, const StoreOpener& openStore) {
    SearchState state;
    ui::runScreen(
        io, [&state, &openStore](ui::Hotkeys& keys) { return renderSearch(keys, state, openStore); }, {},
        [&state, &stores](ui::Io&, const std::string& text) {
            if (!text.empty() || state.keyword.empty()) {
                applyKeyword(state, stores, text);
                return;
            }
            // 直接按 Enter：用新讀的店家資料重新搜尋同一個關鍵字，停在同一頁（頁數變少時 renderSearch 會調整）
            const std::size_t page = state.page;
            applyKeyword(state, stores, state.keyword);
            state.page = page;
        });
}

void registerSearchFeature() {
    registerFavoritesFeature();  // 首頁的「💖 收藏店家」也由 search 負責
    ui::registerFeature(ui::Feature::Search, [](ui::Io& io) {
        runSearch(io, menu::catalog().stores(),
                  [](ui::Io& inner, const std::string& storeName) { ui::openFeature(inner, ui::Feature::Menu, storeName); });
    });
}

}  // namespace search
