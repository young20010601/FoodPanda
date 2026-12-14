#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "search/screen.h"
#include "search/search.h"
#include "ui/widgets.h"

namespace {

// 測試用的店家：不讀 data/ 資料檔
std::vector<common::Store> sampleStores() {
    return {
        {1, "池上便當", "便當", "公館", {{101, "雞腿便當", 110, -1}, {102, "排骨便當", 100, 0}}},
        {2, "Lemon Tea House", "飲料", "溫州街", {{201, "檸檬紅茶", 40, -1}, {202, "Honey Lemon", 55, -1}}},
        {3, "阿明便當", "便當", "118巷", {{301, "滷肉飯", 50, -1}}},
        {4, "雞腿王", "便當", "公館", {{401, "雞腿飯", 120, -1}}},
    };
}

// n 家店，每家一道名稱含「雞」的餐點
std::vector<common::Store> manyStores(int n) {
    std::vector<common::Store> stores;
    for (int i = 1; i <= n; ++i) {
        stores.push_back({i, "店" + std::to_string(i), "麵食", "公館", {{i * 100 + 1, "雞肉麵" + std::to_string(i), 80, -1}}});
    }
    return stores;
}

std::vector<std::string> names(const std::vector<search::SearchResult>& results) {
    std::vector<std::string> out;
    for (const auto& r : results) {
        out.push_back(r.kind == search::MatchKind::Item ? r.itemName + "@" + r.storeName : r.storeName);
    }
    return out;
}

std::string joined(const ui::Block& block) {
    std::string text;
    for (const auto& line : block) {
        text += line + "\n";
    }
    return text;
}

const search::StoreOpener NO_OPEN = [](ui::Io&, const std::string&) {};

}  // namespace

TEST(SearchMatchTest, ChineseSubstringAndCaseInsensitiveEnglish) {
    EXPECT_TRUE(search::matches("雞腿便當", "腿便"));
    EXPECT_FALSE(search::matches("雞腿便當", "排骨"));
    EXPECT_TRUE(search::matches("Lemon Tea House", "lemon"));
    EXPECT_TRUE(search::matches("Lemon Tea House", "TEA h"));
    EXPECT_TRUE(search::matches("85度C", "85度c"));
    EXPECT_FALSE(search::matches("任何文字", ""));
}

TEST(SearchStoresTest, BlankKeywordGivesNoResults) {
    EXPECT_TRUE(search::searchStores(sampleStores(), "").empty());
    EXPECT_TRUE(search::searchStores(sampleStores(), "   \t ").empty());
}

TEST(SearchStoresTest, NoMatchGivesNoResults) { EXPECT_TRUE(search::searchStores(sampleStores(), "披薩").empty()); }

TEST(SearchStoresTest, TrimsKeywordAndListsStoresBeforeItems) {
    const auto results = search::searchStores(sampleStores(), "  雞腿 ");
    ASSERT_EQ(results.size(), 3u);
    // 店名符合的店家先列，再列餐點（各自照店家順序）；餐點附所屬店名
    EXPECT_EQ(names(results), (std::vector<std::string>{"雞腿王", "雞腿便當@池上便當", "雞腿飯@雞腿王"}));
    EXPECT_EQ(results[0].kind, search::MatchKind::StoreName);
    EXPECT_EQ(results[1].kind, search::MatchKind::Item);
    EXPECT_EQ(results[1].price, 110);
}

TEST(SearchStoresTest, EnglishIgnoresCaseForStoresAndItems) {
    const auto results = search::searchStores(sampleStores(), "LEMON");
    EXPECT_EQ(names(results), (std::vector<std::string>{"Lemon Tea House", "Honey Lemon@Lemon Tea House"}));
}

TEST(SearchStoresTest, CategoryMatchListsStoresOnceAndMarksKind) {
    const auto results = search::searchStores(sampleStores(), "便當");
    ASSERT_EQ(results.size(), 5u);
    // 池上便當、阿明便當店名符合；雞腿王只有種類符合；種類符合不會把店裡的餐點都列出來，
    // 只列名稱含「便當」的餐點
    EXPECT_EQ(names(results), (std::vector<std::string>{"池上便當", "阿明便當", "雞腿王", "雞腿便當@池上便當",
                                                         "排骨便當@池上便當"}));
    EXPECT_EQ(results[0].kind, search::MatchKind::StoreName);
    EXPECT_EQ(results[1].kind, search::MatchKind::StoreName);
    EXPECT_EQ(results[2].kind, search::MatchKind::StoreCategory);
    EXPECT_EQ(results[2].category, "便當");
    EXPECT_TRUE(results[4].soldOut);
}

TEST(SearchStoresTest, AreaMatchListsStoresAndNameOrCategoryWins) {
    const auto results = search::searchStores(sampleStores(), "公館");
    ASSERT_EQ(results.size(), 2u);
    // 池上便當、雞腿王在公館：只列店家，不列店裡的餐點
    EXPECT_EQ(names(results), (std::vector<std::string>{"池上便當", "雞腿王"}));
    EXPECT_EQ(results[0].kind, search::MatchKind::StoreArea);
    EXPECT_EQ(results[0].area, "公館");

    // 同一家店店名和商圈都符合時只列一次，標示店名符合
    std::vector<common::Store> stores = {{9, "公館水煎包", "早餐", "公館", {}}};
    const auto both = search::searchStores(stores, "公館");
    ASSERT_EQ(both.size(), 1u);
    EXPECT_EQ(both[0].kind, search::MatchKind::StoreName);
    // 種類和商圈都符合時標示種類符合
    stores = {{9, "小店", "便當", "便當街", {}}};
    const auto categoryFirst = search::searchStores(stores, "便當");
    ASSERT_EQ(categoryFirst.size(), 1u);
    EXPECT_EQ(categoryFirst[0].kind, search::MatchKind::StoreCategory);
}

TEST(SearchStoresTest, PageCount) {
    EXPECT_EQ(search::pageCount(0), 1u);
    EXPECT_EQ(search::pageCount(10), 1u);
    EXPECT_EQ(search::pageCount(11), 2u);
    EXPECT_EQ(search::pageCount(22), 3u);
}

TEST(SearchScreenTest, MessagesForIdleBlankAndNoResult) {
    ui::setLang(ui::Lang::Zh);
    search::SearchState state;
    ui::Hotkeys keys;
    EXPECT_NE(joined(search::renderSearch(keys, state, NO_OPEN)).find("搜尋店家、餐點"), std::string::npos);

    search::applyKeyword(state, sampleStores(), "");
    EXPECT_EQ(state.status, search::Status::EmptyKeyword);
    EXPECT_NE(joined(search::renderSearch(keys, state, NO_OPEN)).find("請輸入關鍵字"), std::string::npos);

    search::applyKeyword(state, sampleStores(), "披薩");
    EXPECT_EQ(state.status, search::Status::NoResult);
    EXPECT_NE(joined(search::renderSearch(keys, state, NO_OPEN)).find("找不到相關的餐廳或餐點"), std::string::npos);
    EXPECT_EQ(keys.size(), 0u);
}

TEST(SearchScreenTest, CategoryResultIsMarked) {
    ui::setLang(ui::Lang::Zh);
    search::SearchState state;
    search::applyKeyword(state, sampleStores(), "便當");
    ui::Hotkeys keys;
    EXPECT_NE(joined(search::renderSearch(keys, state, NO_OPEN)).find("種類符合：便當"), std::string::npos);
}

TEST(SearchScreenTest, AreaResultIsMarked) {
    ui::setLang(ui::Lang::Zh);
    search::SearchState state;
    search::applyKeyword(state, sampleStores(), "公館");
    ui::Hotkeys keys;
    const std::string text = joined(search::renderSearch(keys, state, NO_OPEN));
    EXPECT_NE(text.find("商圈符合：公館"), std::string::npos);
    EXPECT_EQ(keys.size(), 2u);
}

TEST(SearchScreenTest, TenPerPageWithPagingButtonsOnlyWhenNeeded) {
    ui::setLang(ui::Lang::Zh);
    search::SearchState state;
    search::applyKeyword(state, manyStores(22), "雞");
    ASSERT_EQ(state.results.size(), 22u);

    ui::Hotkeys first;
    std::string text = joined(search::renderSearch(first, state, NO_OPEN));
    EXPECT_EQ(first.size(), 11u);  // 10 筆 + 下一頁
    EXPECT_NE(text.find("下一頁"), std::string::npos);
    EXPECT_EQ(text.find("上一頁"), std::string::npos);
    EXPECT_NE(text.find("第 1／3 頁"), std::string::npos);

    state.page = 2;
    ui::Hotkeys last;
    text = joined(search::renderSearch(last, state, NO_OPEN));
    EXPECT_EQ(last.size(), 3u);  // 2 筆 + 上一頁
    EXPECT_NE(text.find("上一頁"), std::string::npos);
    EXPECT_EQ(text.find("下一頁"), std::string::npos);

    state.page = 99;  // 頁數超出範圍時停在最後一頁
    ui::Hotkeys clamped;
    search::renderSearch(clamped, state, NO_OPEN);
    EXPECT_EQ(state.page, 2u);

    search::applyKeyword(state, manyStores(10), "雞");  // 剛好 10 筆：沒有分頁按鈕
    ui::Hotkeys single;
    text = joined(search::renderSearch(single, state, NO_OPEN));
    EXPECT_EQ(single.size(), 10u);
    EXPECT_EQ(text.find("頁"), std::string::npos);
}

TEST(SearchScreenTest, EveryLineFitsScreenWidthInBothLanguages) {
    const std::string longName(30, 'W');  // 很寬的店名和餐點名稱
    std::vector<common::Store> stores = {
        {1, longName + "超級長的店名" + longName, "便當", "很長很長的商圈名稱很長很長的商圈名稱",
         {{101, "雞" + longName + "超級長的餐點名稱" + longName, 100000, 0}}},
        {2, "雞腿店", "便當", "公館", {}},
    };
    // 全螢幕關閉（寬 92）和幾種視窗寬度都檢查：每行不超過畫面寬度，搜尋框剛好拉滿
    for (const std::size_t cols : {std::size_t{0}, std::size_t{100}, std::size_t{160}, std::size_t{250}}) {
        ui::setFullScreenEnabled(cols > 0);
        ui::setScreenSize({cols > 0 ? cols : 100, 40});
        for (const auto lang : {ui::Lang::Zh, ui::Lang::En}) {
            ui::setLang(lang);
            search::SearchState state;
            // 很長的關鍵字也要檢查（搜尋框會截斷）
            for (const std::string& key : std::vector<std::string>{"雞", "便當", "商圈", "W", "", "披薩", "雞" + longName + longName + longName}) {
                search::applyKeyword(state, stores, key);
                ui::Hotkeys keys;
                const ui::Block screen = search::renderSearch(keys, state, NO_OPEN);
                EXPECT_EQ(ui::displayWidth(screen.front()), ui::screenWidth());
                for (const auto& line : screen) {
                    EXPECT_LE(ui::displayWidth(line), ui::screenWidth()) << line;
                }
            }
            search::applyKeyword(state, manyStores(25), "雞");
            state.page = 1;
            ui::Hotkeys keys;
            for (const auto& line : search::renderSearch(keys, state, NO_OPEN)) {
                EXPECT_LE(ui::displayWidth(line), ui::screenWidth()) << line;
            }
        }
    }
    ui::setFullScreenEnabled(false);
    ui::setScreenSize(ui::DEFAULT_SCREEN);
    ui::setLang(ui::Lang::Zh);
}

TEST(SearchFlowTest, SearchOpenStoreResearchAndPage) {
    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    // 搜「雞腿」→ 選第 2 筆（雞腿便當，在池上便當）→ 重新搜「雞」（25 筆，3 頁）→ 11 下一頁 → 選第 2 頁第 1 筆 → 0 返回
    std::vector<common::Store> stores = sampleStores();
    for (auto& s : manyStores(22)) {
        s.id += 100;
        s.name = "麵店" + std::to_string(s.id - 100);
        stores.push_back(s);
    }
    std::istringstream in("雞腿\n2\n雞\n11\n1\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::vector<std::string> opened;
    search::runSearch(io, stores, [&](ui::Io&, const std::string& name) { opened.push_back(name); });
    // 「雞」：店名符合 1 家（雞腿王）+ 餐點 2 道 + 麵店 22 道 = 25 筆；第 11 筆是麵店8 的雞肉麵
    EXPECT_EQ(opened, (std::vector<std::string>{"池上便當", "麵店8"}));
    EXPECT_NE(out.str().find("第 2／3 頁"), std::string::npos);
}
