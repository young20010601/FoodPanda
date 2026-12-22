#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "account/account.h"
#include "common/safe_file.h"
#include "menu/screen.h"
#include "search/favorites.h"
#include "search/screen.h"
#include "search/search.h"
#include "ui/app.h"
#include "ui/features.h"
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

// ── 收藏店家 ──
namespace {

const common::User FAVORITE_USER{"B12902001", "小明", "資工系"};

std::string readAll(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

void writeAll(const std::filesystem::path& path, const std::string& text) {
    std::ofstream(path, std::ios::binary) << text;
}

// 暫存資料夾：預設店家目錄、收藏檔；登入 FAVORITE_USER。結束時全部換回來
class FavoritesTest : public ::testing::Test {
protected:
    void SetUp() override {
        originalCatalog_ = menu::catalog();
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_favorites_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        std::filesystem::create_directories(dir_);
        ASSERT_GE(menu::catalog().load(dir_ / "stores.txt"), 0);
        ASSERT_GE(menu::catalog().stores().size(), 3u);
        path_ = dir_ / "favorites.txt";
        search::setFavoritesPath(path_);
        menu::setHomeDistanceProvider({});
        account::setCurrentUser(FAVORITE_USER);
        ui::setLang(ui::Lang::Zh);
        ui::setAnimationsEnabled(false);
    }
    void TearDown() override {
        account::logout();
        search::setFavoritesPath(search::FAVORITES_PATH);
        menu::setHomeDistanceProvider({});
        menu::catalog() = originalCatalog_;
        ui::setFullScreenEnabled(false);
        ui::setScreenSize(ui::DEFAULT_SCREEN);
        ui::setLang(ui::Lang::Zh);
        ui::setAnimationsEnabled(true);
        std::filesystem::remove_all(dir_);
    }

    const common::Store& store(std::size_t i) const { return menu::catalog().stores()[i]; }

    // 用 input 跑收藏畫面，回傳輸出；opened 記下打開的店
    std::string run(const std::string& input) {
        std::istringstream in(input);
        std::ostringstream out;
        ui::Io io{in, out};
        search::runFavorites(io, [this](ui::Io&, const std::string& name) { opened_.push_back(name); });
        return out.str();
    }

    std::filesystem::path dir_;
    std::filesystem::path path_;
    menu::StoreCatalog originalCatalog_;
    std::vector<std::string> opened_;
};

}  // namespace

TEST_F(FavoritesTest, MissingFileIsEmptyAndAddRemoveDuplicate) {
    search::FavoriteStore favorites(path_);
    ASSERT_TRUE(favorites.refresh());  // 檔案不存在：當作沒有收藏，不報錯
    EXPECT_TRUE(favorites.storesOf("B12902001").empty());

    EXPECT_EQ(favorites.add("B12902001", 3), search::FavoriteResult::Done);
    EXPECT_EQ(favorites.add("B12902001", 1), search::FavoriteResult::Done);
    EXPECT_EQ(favorites.add("B12902001", 3), search::FavoriteResult::AlreadyFavorite);  // 不能重複
    EXPECT_EQ(favorites.add("B12902002", 3), search::FavoriteResult::Done);              // 別人收藏同一家可以
    EXPECT_EQ(favorites.storesOf("B12902001"), (std::vector<int>{3, 1}));
    EXPECT_EQ(readAll(path_), "B12902001\t3\nB12902001\t1\nB12902002\t3\n");

    EXPECT_EQ(favorites.remove("B12902001", 3), search::FavoriteResult::Done);
    EXPECT_EQ(favorites.remove("B12902001", 3), search::FavoriteResult::NotFavorite);
    EXPECT_EQ(favorites.storesOf("B12902001"), (std::vector<int>{1}));
    EXPECT_EQ(favorites.storesOf("B12902002"), (std::vector<int>{3}));  // 別人的不受影響
    EXPECT_EQ(readAll(path_), "B12902001\t1\nB12902002\t3\n");
    // 沒有留下鎖或暫存檔
    EXPECT_FALSE(std::filesystem::exists(common::lockPathOf(path_)));
}

TEST_F(FavoritesTest, BrokenLinesAndOtherCustomersAreKeptWhenSaving) {
    writeAll(path_, "B12902001\t2\n壞掉的一行\nB12902002\tabc\n\tB12902001\nB12902003\t5\r\nB12902001\t0\n");
    search::FavoriteStore favorites(path_);
    ASSERT_TRUE(favorites.refresh());
    EXPECT_EQ(favorites.storesOf("B12902001"), (std::vector<int>{2}));
    EXPECT_EQ(favorites.storesOf("B12902003"), (std::vector<int>{5}));  // Windows 換行也讀得懂

    EXPECT_EQ(favorites.add("B12902001", 4), search::FavoriteResult::Done);
    EXPECT_EQ(favorites.remove("B12902001", 2), search::FavoriteResult::Done);
    // 壞行原樣留著（包含 \r），別人的收藏也在
    EXPECT_EQ(readAll(path_), "壞掉的一行\nB12902002\tabc\n\tB12902001\nB12902003\t5\r\nB12902001\t0\nB12902001\t4\n");
}

TEST_F(FavoritesTest, TwoWindowsDoNotOverwriteEachOther) {
    // 兩個視窗各自讀過檔：A 加的、B 加的都要留下來；B 看不到 A 剛加的，也不能重複加
    search::FavoriteStore windowA(path_);
    search::FavoriteStore windowB(path_);
    ASSERT_TRUE(windowA.refresh());
    ASSERT_TRUE(windowB.refresh());
    EXPECT_EQ(windowA.add("B12902001", 1), search::FavoriteResult::Done);
    EXPECT_EQ(windowB.add("B12902001", 2), search::FavoriteResult::Done);
    EXPECT_EQ(windowB.add("B12902001", 1), search::FavoriteResult::AlreadyFavorite);
    EXPECT_EQ(windowA.remove("B12902001", 2), search::FavoriteResult::Done);  // A 沒看過 2 也能移除
    search::FavoriteStore check(path_);
    ASSERT_TRUE(check.refresh());
    EXPECT_EQ(check.storesOf("B12902001"), (std::vector<int>{1}));
}

TEST_F(FavoritesTest, ConcurrentSavesLoseNothing) {
    // 兩個視窗同時一直存檔：每一筆都要留下來，沒有重複
    constexpr int PER_WINDOW = 30;
    auto addMany = [this](int first) {
        search::FavoriteStore window(path_);
        for (int i = 0; i < PER_WINDOW; ++i) {
            EXPECT_EQ(window.add("B12902001", first + i), search::FavoriteResult::Done);
        }
    };
    std::thread a(addMany, 1);
    std::thread b(addMany, 1001);
    a.join();
    b.join();
    search::FavoriteStore check(path_);
    ASSERT_TRUE(check.refresh());
    EXPECT_EQ(check.storesOf("B12902001").size(), static_cast<std::size_t>(PER_WINDOW * 2));
}

TEST_F(FavoritesTest, NotLoggedInAsksToLogIn) {
    account::logout();
    const std::string text = run("0\n");
    EXPECT_NE(text.find("收藏店家要先登入"), std::string::npos);
    EXPECT_EQ(text.find("敬請期待"), std::string::npos);
}

TEST_F(FavoritesTest, FeatureIsRegisteredAndEmptyListShowsHint) {
    search::registerFavoritesFeature();
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::openFeature(io, ui::Feature::Favorites);
    EXPECT_NE(out.str().find("還沒有收藏的店家，按 1 新增收藏"), std::string::npos);
    EXPECT_EQ(out.str().find("敬請期待"), std::string::npos);
}

TEST_F(FavoritesTest, AddBySearchOpenMenuAndRemove) {
    const std::string first = store(0).name;
    const std::string second = store(1).name;
    // 1 新增 → 搜第一家店名 → 選 1 加入；2 新增（現在 1 是店、2 新增、3 移除）→ 搜第二家 → 選 1；
    // 1 打開第一家的菜單；再新增第一家（重複）；4 移除 → 1 移除第一家；0 離開
    const std::string text =
        run("1\n" + first + "\n1\n2\n" + second + "\n1\n1\n3\n" + first + "\n1\n4\n1\n0\n");
    EXPECT_NE(text.find("已收藏「" + first + "」"), std::string::npos);
    EXPECT_NE(text.find("已收藏「" + second + "」"), std::string::npos);
    EXPECT_NE(text.find("「" + first + "」已經收藏過了"), std::string::npos);
    EXPECT_NE(text.find("已移除「" + first + "」"), std::string::npos);
    EXPECT_EQ(opened_, (std::vector<std::string>{first}));  // 跟搜尋一樣用店名打開菜單
    search::FavoriteStore check(path_);
    ASSERT_TRUE(check.refresh());
    EXPECT_EQ(check.storesOf(FAVORITE_USER.studentId), (std::vector<int>{store(1).id}));
}

TEST_F(FavoritesTest, NumbersMatchHomeCardsAndDeletedStoresAreHidden) {
    // 首頁推薦卡跟收藏用同一個 menu::storeCard：沒有 distance 估算時等於 homeCards 的卡
    for (const ui::StoreCard& home : menu::homeCards(menu::catalog())) {
        const common::Store* s = menu::catalog().findStore(home.name);
        ASSERT_NE(s, nullptr);
        const ui::StoreCard card = menu::storeCard(*s);
        EXPECT_EQ(card.rating10, home.rating10);
        EXPECT_EQ(card.reviews, home.reviews);
        EXPECT_EQ(card.fee, home.fee);
        EXPECT_EQ(card.distanceM, home.distanceM);
        EXPECT_EQ(card.minutes, home.minutes);
    }
    // 有 distance 估算時套用估算（首頁推薦卡也是）
    menu::setHomeDistanceProvider([](const common::Store&) { return menu::HomeDistance{1234, 21}; });
    EXPECT_EQ(menu::storeCard(store(0)).distanceM, 1234);
    EXPECT_EQ(menu::storeCard(store(0)).minutes, 21);

    // 收藏畫面顯示的就是這兩行；已經不存在的店（編號 99999）不顯示、不報錯
    writeAll(path_, "B12902001\t99999\nB12902001\t" + std::to_string(store(0).id) + "\n");
    const ui::StoreCard card = menu::storeCard(store(0));
    const std::string text = run("0\n");
    EXPECT_NE(text.find(ui::storeRatingLine(card)), std::string::npos);
    EXPECT_NE(text.find(ui::storeFeeLine(card)), std::string::npos);
    EXPECT_NE(text.find("1234 m"), std::string::npos) << "距離跟首頁同格式";
    EXPECT_EQ(text.find("錯誤"), std::string::npos);
}

TEST_F(FavoritesTest, EnterShowsFavoriteAddedInAnotherWindow) {
    search::registerFavoritesFeature();  // 註冊重新讀檔
    writeAll(path_, "B12902001\t" + std::to_string(store(0).id) + "\n");
    // 進來後按 1 打開第一家（假的打開動作裡模擬另一個視窗加了第二家），回來後直接按 Enter 重新整理
    std::istringstream in("1\n\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::string beforeRefresh;
    search::runFavorites(io, [&](ui::Io&, const std::string&) {
        search::FavoriteStore other(path_);
        EXPECT_EQ(other.add("B12902001", store(1).id), search::FavoriteResult::Done);
        beforeRefresh = out.str();
    });
    const std::string afterRefresh = out.str().substr(beforeRefresh.size());
    EXPECT_NE(afterRefresh.find(store(1).name), std::string::npos);
}

TEST_F(FavoritesTest, EveryLineFitsScreenWidthInBothLanguages) {
    writeAll(path_, "B12902001\t" + std::to_string(store(0).id) + "\nB12902001\t" + std::to_string(store(1).id) + "\n");
    for (const std::size_t cols : {std::size_t{100}, std::size_t{160}}) {
        ui::setFullScreenEnabled(true);
        ui::setScreenSize({cols, cols == 100 ? std::size_t{40} : std::size_t{45}});
        for (const auto lang : {ui::Lang::Zh, ui::Lang::En}) {
            ui::setLang(lang);
            // 清單、搜尋結果（很多家）、找不到、移除畫面
            for (const std::string input : {"0\n", "3\n便當\n0\n", "3\n公館\n0\n", "3\n披薩\n0\n", "4\n0\n"}) {
                // 全螢幕用游標定位印每一列：用定位碼和換行切開，每一段都不能超過畫面寬度
                const std::string text = run(input);
                const std::regex rowBreak("\x1b\\[[0-9]+;[0-9]+H|\n");
                for (std::sregex_token_iterator it(text.begin(), text.end(), rowBreak, -1), end; it != end; ++it) {
                    EXPECT_LE(ui::displayWidth(it->str()), cols) << input << it->str();
                }
            }
        }
    }
}

// 店名有數字：搜尋「85」「50」不會被當成按鈕號碼，找得到 85度C、50嵐；選第 1 筆打開那家店
TEST(SearchFlowTest, NumericKeywordFindsStoresWithDigits) {
    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    std::vector<common::Store> stores = sampleStores();
    common::Store bakery;
    bakery.id = 85;
    bakery.name = "85度C";
    bakery.category = "甜點";
    bakery.area = "公館";
    stores.push_back(bakery);
    common::Store tea = bakery;
    tea.id = 50;
    tea.name = "50嵐";
    tea.category = "飲料";
    stores.push_back(tea);
    std::istringstream in("85\n1\n50\n1\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::vector<std::string> opened;
    search::runSearch(io, stores, [&](ui::Io&, const std::string& name) { opened.push_back(name); });
    EXPECT_EQ(opened, (std::vector<std::string>{"85度C", "50嵐"}));
    EXPECT_EQ(out.str().find("沒有這個號碼"), std::string::npos);
}
