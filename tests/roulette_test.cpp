#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "roulette/roulette.h"
#include "roulette/screen.h"
#include "ui/widgets.h"

namespace {

std::vector<common::Store> sampleStores() {
    return {
        {1, "可點餐店", "便當", "公館", {{101, "雞腿便當", 110, -1}}},
        {2, "售完店", "便當", "溫州街", {{201, "排骨便當", 100, 0}}},
        {3, "空菜單店", "便當", "118巷", {}},
        {4, "別類店", "飲料", "公館", {{401, "紅茶", 30, -1}}},
    };
}

}  // namespace

TEST(RouletteTest, EligibleStoresRequireMatchingCategoryAndAvailableItem) {
    const auto stores = sampleStores();

    const auto eligible = roulette::eligibleStores(stores, "便當");
    ASSERT_EQ(eligible.size(), 1u);
    EXPECT_EQ(eligible[0]->name, "可點餐店");
    EXPECT_TRUE(roulette::eligibleStores(stores, "甜點").empty());
}

TEST(RouletteTest, SpinOpensTheSelectedStoreMenu) {
    const auto stores = sampleStores();
    std::istringstream input("1\n1\n1\n0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    const bool wasFullScreen = ui::fullScreenEnabled();
    const bool wereAnimationsEnabled = ui::animationsEnabled();
    ui::setFullScreenEnabled(false);
    ui::setAnimationsEnabled(false);

    std::string openedStore;
    roulette::runRoulette(io, stores, [&openedStore](ui::Io&, const std::string& storeName) {
        openedStore = storeName;
    });

    ui::setFullScreenEnabled(wasFullScreen);
    ui::setAnimationsEnabled(wereAnimationsEnabled);
    EXPECT_EQ(openedStore, "可點餐店");
    const std::string rendered = output.str();
    EXPECT_NE(rendered.find("🎉🎊👏"), std::string::npos);
    EXPECT_NE(rendered.find('\a'), std::string::npos);
    EXPECT_TRUE(rendered.find("輸入 1 開始轉動") != std::string::npos ||
                rendered.find("Press 1 to spin") != std::string::npos);
    EXPECT_NE(rendered.find("\x1b[48;5;"), std::string::npos);
    EXPECT_NE(rendered.find("◀"), std::string::npos);
}

TEST(RouletteTest, RendersColoredSectorsForEachEligibleStore) {
    const std::vector<common::Store> stores = {
        {1, "甲店", "便當", "公館", {{101, "雞腿便當", 110, -1}}},
        {2, "乙店", "便當", "溫州街", {{201, "排骨便當", 100, -1}}},
    };
    std::istringstream input("1\n0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    const bool wasFullScreen = ui::fullScreenEnabled();
    const bool wereAnimationsEnabled = ui::animationsEnabled();
    ui::setFullScreenEnabled(false);
    ui::setAnimationsEnabled(false);

    roulette::runRoulette(io, stores, [](ui::Io&, const std::string&) {});

    ui::setFullScreenEnabled(wasFullScreen);
    ui::setAnimationsEnabled(wereAnimationsEnabled);
    const std::string rendered = output.str();
    EXPECT_NE(rendered.find("\x1b[48;5;217m"), std::string::npos);
    EXPECT_NE(rendered.find("\x1b[48;5;157m"), std::string::npos);
    EXPECT_NE(rendered.find("◀"), std::string::npos);
    EXPECT_TRUE(rendered.find("輸入 1 開始轉動") != std::string::npos ||
                rendered.find("Press 1 to spin") != std::string::npos);
}

TEST(RouletteTest, DecliningOffersRerollAndCategorySelection) {
    const auto stores = sampleStores();
    std::istringstream input("1\n1\n2\n1\n1\n2\n2\n0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    const bool wasFullScreen = ui::fullScreenEnabled();
    const bool wereAnimationsEnabled = ui::animationsEnabled();
    ui::setFullScreenEnabled(false);
    ui::setAnimationsEnabled(false);

    roulette::runRoulette(io, stores, [](ui::Io&, const std::string&) {});

    ui::setFullScreenEnabled(wasFullScreen);
    ui::setAnimationsEnabled(wereAnimationsEnabled);
    EXPECT_NE(output.str().find("在此類別重新抽一次"), std::string::npos);
    EXPECT_NE(output.str().find("重新選擇類別"), std::string::npos);
}

TEST(RouletteTest, EmptyCategoryShowsNoticeAndKeepsCategoryPickerOpen) {
    const std::vector<common::Store> stores = {
        {1, "售完店", "便當", "公館", {{101, "雞腿便當", 110, 0}}},
    };
    std::istringstream input("1\n0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    const bool wasFullScreen = ui::fullScreenEnabled();
    ui::setFullScreenEnabled(false);

    roulette::runRoulette(io, stores, [](ui::Io&, const std::string&) {});

    ui::setFullScreenEnabled(wasFullScreen);
    EXPECT_NE(output.str().find("這個類別目前沒有可點餐的店家"), std::string::npos);
}

// 選好類別後另一個視窗改了菜單（售完的餐點補貨）：直接按 Enter 重新整理，轉盤上就多了那家店
TEST(RouletteTest, BlankEnterRefreshShowsRestockedStore) {
    static std::vector<common::Store> stores;  // 假裝是 menu::catalog() 裡的資料
    static bool armed = false;
    stores = sampleStores();
    armed = true;
    ui::addDataRefresher([] {
        if (armed) {
            stores[1].items[0].stock = -1;  // 另一個視窗把「售完店」的排骨便當改成不限量
        }
    });
    std::istringstream input("1\n\n0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    const bool wasFullScreen = ui::fullScreenEnabled();
    const bool wereAnimationsEnabled = ui::animationsEnabled();
    ui::setFullScreenEnabled(false);
    ui::setAnimationsEnabled(false);
    roulette::runRoulette(io, stores, [](ui::Io&, const std::string&) {});
    armed = false;
    ui::setFullScreenEnabled(wasFullScreen);
    ui::setAnimationsEnabled(wereAnimationsEnabled);

    const std::string rendered = output.str();
    const std::size_t refreshedFrame = rendered.rfind("\x1b[2J");
    ASSERT_NE(refreshedFrame, std::string::npos);
    EXPECT_EQ(rendered.substr(0, refreshedFrame).find("售完店"), std::string::npos);  // 重新整理前不在轉盤上
    EXPECT_NE(rendered.find("售完店", refreshedFrame), std::string::npos);
    EXPECT_EQ(rendered.find("畫面上沒有這個號碼"), std::string::npos);
}
