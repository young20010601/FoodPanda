#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "filter/filter.h"
#include "filter/screen.h"
#include "ui/widgets.h"

namespace {

// 測試用的店家：不讀 data/ 資料檔
std::vector<common::Store> sampleStores() {
    return {
        {1, "池上便當", "便當", "公館", {{101, "雞腿便當", 110, -1}, {102, "排骨便當", 100, -1}}},
        {2, "檸檬茶", "飲料", "溫州街", {{201, "檸檬紅茶", 40, -1}, {202, "蜂蜜檸檬", 55, -1}}},
        {3, "阿明便當", "便當", "118巷", {{301, "滷肉飯", 30, 0}, {302, "雞肉飯", 60, -1}}},
        {4, "雞腿王", "便當", "公館", {{401, "雞腿飯", 120, -1}}},
        {5, "空店", "麵食", "公館", {}},
    };
}

// 評分：1 號 4.5（2 則）、2 號 3.0（1 則）、4 號 4.5（5 則），其他沒有評論
review::Summary sampleRating(int storeId) {
    static const std::map<int, review::Summary> ratings = {{1, {2, 45}}, {2, {1, 30}}, {4, {5, 45}}};
    const auto it = ratings.find(storeId);
    return it == ratings.end() ? review::Summary{} : it->second;
}

bool samplePartner(int storeId) {
    return storeId == 2;
}

std::vector<filter::StoreInfo> sampleInfos() {
    return filter::describe(sampleStores(), sampleRating, samplePartner);
}

std::vector<int> ids(const std::vector<filter::StoreInfo>& stores) {
    std::vector<int> out;
    for (const auto& s : stores) {
        out.push_back(s.id);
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

const filter::StoreOpener NO_OPEN = [](ui::Io&, const std::string&) {};

}  // namespace

TEST(FilterTest, CheapestPriceSkipsSoldOutItems) {
    const auto stores = sampleStores();
    EXPECT_EQ(filter::cheapestPrice(stores[0]), 100);
    EXPECT_EQ(filter::cheapestPrice(stores[2]), 60);  // 30 元的售完了
    EXPECT_EQ(filter::cheapestPrice(stores[4]), -1);  // 沒有餐點
    const common::Store allSoldOut{9, "全售完", "便當", "公館", {{901, "A", 80, 0}, {902, "B", 70, 0}}};
    EXPECT_EQ(filter::cheapestPrice(allSoldOut), 70);
}

TEST(FilterTest, DescribeCopiesRatingAndPartner) {
    const auto infos = sampleInfos();
    ASSERT_EQ(infos.size(), 5u);
    EXPECT_EQ(infos[0].rating10, 45);
    EXPECT_EQ(infos[0].reviewCount, 2);
    EXPECT_FALSE(infos[0].partner);
    EXPECT_TRUE(infos[1].partner);
    EXPECT_EQ(infos[2].reviewCount, 0);
}

TEST(FilterTest, NoOptionsKeepsAllStoresInOrder) {
    EXPECT_EQ(ids(filter::apply(sampleInfos(), {})), (std::vector<int>{1, 2, 3, 4, 5}));
}

TEST(FilterTest, CategoryAreaAndPartner) {
    filter::Options o;
    o.category = "便當";
    EXPECT_EQ(ids(filter::apply(sampleInfos(), o)), (std::vector<int>{1, 3, 4}));
    o.area = "公館";
    EXPECT_EQ(ids(filter::apply(sampleInfos(), o)), (std::vector<int>{1, 4}));

    filter::Options partner;
    partner.partnersOnly = true;
    EXPECT_EQ(ids(filter::apply(sampleInfos(), partner)), (std::vector<int>{2}));
}

TEST(FilterTest, PriceRanges) {
    filter::Options o;
    o.price = filter::PriceRange::UpTo50;
    EXPECT_EQ(ids(filter::apply(sampleInfos(), o)), (std::vector<int>{2}));
    o.price = filter::PriceRange::From51To100;
    EXPECT_EQ(ids(filter::apply(sampleInfos(), o)), (std::vector<int>{1, 3}));
    o.price = filter::PriceRange::From101To200;
    EXPECT_EQ(ids(filter::apply(sampleInfos(), o)), (std::vector<int>{4}));  // 沒有餐點的店不算

    // 邊界：200、201、300、301
    const std::vector<common::Store> pricey = {
        {11, "A", "火鍋", "公館", {{1101, "鍋", 200, -1}}},
        {12, "B", "火鍋", "公館", {{1201, "鍋", 201, -1}}},
        {13, "C", "火鍋", "公館", {{1301, "鍋", 300, -1}}},
        {14, "D", "火鍋", "公館", {{1401, "鍋", 301, -1}}},
    };
    const auto infos = filter::describe(pricey, {}, {});
    o.price = filter::PriceRange::From101To200;
    EXPECT_EQ(ids(filter::apply(infos, o)), (std::vector<int>{11}));
    o.price = filter::PriceRange::From201To300;
    EXPECT_EQ(ids(filter::apply(infos, o)), (std::vector<int>{12, 13}));
    // 超過 $300 的店只有「不限」會列出
    o.price = filter::PriceRange::Any;
    EXPECT_EQ(ids(filter::apply(infos, o)), (std::vector<int>{11, 12, 13, 14}));
}

TEST(FilterTest, MinRatingExcludesStoresWithoutReviews) {
    filter::Options o;
    o.rating = filter::MinRating::Three;
    EXPECT_EQ(ids(filter::apply(sampleInfos(), o)), (std::vector<int>{1, 2, 4}));
    o.rating = filter::MinRating::Four;
    EXPECT_EQ(ids(filter::apply(sampleInfos(), o)), (std::vector<int>{1, 4}));
    o.rating = filter::MinRating::FourHalf;
    EXPECT_EQ(ids(filter::apply(sampleInfos(), o)), (std::vector<int>{1, 4}));
}

TEST(FilterTest, SortByRatingThenReviewCount) {
    filter::Options o;
    o.sort = filter::SortOrder::RatingHigh;
    // 4 和 1 都是 4.5，4 評論多排前面；沒有評論的 3、5 排最後，維持原本順序
    EXPECT_EQ(ids(filter::apply(sampleInfos(), o)), (std::vector<int>{4, 1, 2, 3, 5}));
}

TEST(FilterTest, SortByPriceWithEmptyStoreLast) {
    filter::Options o;
    o.sort = filter::SortOrder::PriceLow;
    EXPECT_EQ(ids(filter::apply(sampleInfos(), o)), (std::vector<int>{2, 3, 1, 4, 5}));
}

TEST(FilterTest, AreasAndCategoryNames) {
    EXPECT_EQ(filter::areasOf(sampleStores()), (std::vector<std::string>{"公館", "溫州街", "118巷"}));
    EXPECT_EQ(filter::categoryFromItem("便當"), "便當");
    EXPECT_EQ(filter::categoryFromItem("Hot pot"), "火鍋");
    EXPECT_EQ(filter::categoryFromItem(""), "");
    EXPECT_EQ(filter::categoryFromItem("不存在"), "");
    EXPECT_EQ(filter::categoryEnglish("飲料"), "Drinks");
}

TEST(FilterScreenTest, ButtonsListChoicesToPickDirectly) {
    ui::setLang(ui::Lang::Zh);
    filter::FilterState state;
    state.page = 3;
    const auto infos = sampleInfos();
    const auto areas = filter::areasOf(sampleStores());
    std::istringstream in;
    std::ostringstream out;
    ui::Io io{in, out};

    ui::Hotkeys keys;
    const std::string text = joined(filter::renderFilter(keys, state, infos, areas, NO_OPEN));
    EXPECT_NE(text.find("符合 5 家"), std::string::npos);
    EXPECT_NE(text.find("尚無評論"), std::string::npos);
    EXPECT_NE(text.find("合作店 9 折"), std::string::npos);
    EXPECT_EQ(state.page, 0u);  // 超過頁數時拉回最後一頁

    keys.press(io, 1);  // 展開「種類」
    EXPECT_EQ(state.open, filter::Panel::Category);
    ui::Hotkeys opened;
    const std::string list = joined(filter::renderFilter(opened, state, infos, areas, NO_OPEN));
    EXPECT_NE(list.find("選擇種類"), std::string::npos);
    EXPECT_NE(list.find("火鍋"), std::string::npos);  // 所有種類都列出來
    // 1～6 條件、7 清除，清單從 8 開始：8 全部、9 便當、10 麵食…
    opened.press(io, 10);
    EXPECT_EQ(state.options.category, "麵食");
    EXPECT_EQ(state.open, filter::Panel::None);  // 選完自動收起

    ui::Hotkeys again;
    filter::renderFilter(again, state, infos, areas, NO_OPEN);
    again.press(io, 4);  // 展開「商圈」
    again.press(io, 4);  // 再按一次收起來
    EXPECT_EQ(state.open, filter::Panel::None);

    ui::Hotkeys area;
    filter::renderFilter(area, state, infos, areas, NO_OPEN);
    area.press(io, 4);
    ui::Hotkeys areaList;
    filter::renderFilter(areaList, state, infos, areas, NO_OPEN);
    areaList.press(io, 9);  // 8 全部、9 公館
    EXPECT_EQ(state.options.area, "公館");

    ui::Hotkeys empty;
    const std::string none = joined(filter::renderFilter(empty, state, infos, areas, NO_OPEN));
    EXPECT_EQ(none.find("沒有符合條件的店家"), std::string::npos);  // 5 號空店是公館的麵食
    empty.press(io, 7);  // 清除全部條件
    EXPECT_EQ(state.options.category, "");
    EXPECT_EQ(state.options.area, "");
}

TEST(FilterScreenTest, RunFilterStartsWithCategoryAndOpensStore) {
    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    // 從「便當」分類進來：1 池上便當、3 阿明便當、4 雞腿王 → 店家按鈕是 8、9、10；先選 10 再 0 返回
    std::istringstream in("10\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::vector<std::string> opened;
    filter::runFilter(io, sampleStores(), sampleRating, samplePartner, "便當",
                      [&](ui::Io&, const std::string& name) { opened.push_back(name); });
    EXPECT_EQ(opened, (std::vector<std::string>{"雞腿王"}));
    EXPECT_NE(out.str().find("符合 3 家"), std::string::npos);
}

TEST(FilterScreenTest, PagingWhenMoreThanTenStores) {
    ui::setLang(ui::Lang::Zh);
    std::vector<common::Store> stores;
    for (int i = 1; i <= 12; ++i) {
        stores.push_back({i, "店" + std::to_string(i), "麵食", "公館", {{i * 100 + 1, "麵", 50 + i, -1}}});
    }
    const auto infos = filter::describe(stores, {}, {});
    filter::FilterState state;
    std::istringstream in;
    std::ostringstream out;
    ui::Io io{in, out};

    ui::Hotkeys keys;
    const std::string first = joined(filter::renderFilter(keys, state, infos, {"公館"}, NO_OPEN));
    EXPECT_NE(first.find("第 1／2 頁"), std::string::npos);
    EXPECT_EQ(first.find("店11"), std::string::npos);
    keys.press(io, static_cast<int>(keys.size()));  // 最後一個按鈕是下一頁
    EXPECT_EQ(state.page, 1u);

    ui::Hotkeys second;
    const std::string page2 = joined(filter::renderFilter(second, state, infos, {"公館"}, NO_OPEN));
    EXPECT_NE(page2.find("店11"), std::string::npos);
    EXPECT_NE(page2.find("上一頁"), std::string::npos);
}
