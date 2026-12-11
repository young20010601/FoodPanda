#include <algorithm>
#include <filesystem>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "menu/menu.h"
#include "menu/screen.h"
#include "partners/partners.h"
#include "partners/screen.h"
#include "ui/features.h"
#include "ui/widgets.h"

TEST(PartnersTest, DemoPartnerIdsReferToNearbyMenuStores) {
    const std::vector<int>& partnerIds = partners::partnerStoreIds();
    ASSERT_EQ(partnerIds.size(), 3u);
    const std::vector<std::string> expectedNames = {"三米三", "59麵館", "阿孟河粉"};
    std::set<int> uniqueIds;
    for (std::size_t i = 0; i < partnerIds.size(); ++i) {
        const int storeId = partnerIds[i];
        EXPECT_GT(storeId, 0);
        EXPECT_TRUE(uniqueIds.insert(storeId).second);
        const auto store = std::find_if(
            menu::defaultStores().begin(), menu::defaultStores().end(),
            [storeId](const common::Store& candidate) { return candidate.id == storeId; });
        ASSERT_NE(store, menu::defaultStores().end());
        EXPECT_EQ(store->name, expectedNames[i]);
        EXPECT_TRUE(store->area == "公館" || store->area == "118巷");
        EXPECT_TRUE(partners::isPartnerStore(storeId));
    }
    EXPECT_FALSE(partners::isPartnerStore(0));
    EXPECT_FALSE(partners::isPartnerStore(-1));
}

TEST(PartnersScreenTest, ShowsDemoNoticeAndOpensPartnerMenu) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_partners_screen_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        bool animationsEnabled;
        ~Cleanup() {
            ui::setLang(ui::Lang::Zh);
            ui::setAnimationsEnabled(animationsEnabled);
            std::filesystem::remove_all(path);
        }
    } cleanup{dir, ui::animationsEnabled()};

    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    menu::registerMenuFeature(dir / "stores.txt");

    std::istringstream input("1\n0\n0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    partners::runPartnersScreen(io);

    EXPECT_NE(output.str().find("非真實簽約店家"), std::string::npos);
    EXPECT_NE(output.str().find("三米三"), std::string::npos);
    EXPECT_NE(output.str().find("雞腿飯"), std::string::npos);
}
