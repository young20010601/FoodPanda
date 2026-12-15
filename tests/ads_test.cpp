#include <algorithm>
#include <filesystem>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

#include "ads/ads.h"
#include "ads/screen.h"
#include "menu/screen.h"
#include "store_account/screen.h"
#include "store_account/store_account.h"
#include "ui/widgets.h"

namespace {

class AdsTest : public ::testing::Test {
protected:
    void SetUp() override {
        originalCatalog_ = menu::catalog();
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_ads_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        menuPath_ = dir_ / "data" / "stores.txt";
        adsPath_ = dir_ / "data" / "advertisement.txt";
        accountPath_ = dir_ / "data" / "store_accounts.txt";
        ASSERT_GE(menu::catalog().load(menuPath_), 0);
        store_account::logout();
        ui::setLang(ui::Lang::Zh);
    }

    void TearDown() override {
        store_account::logout();
        ui::setHomeAdvertisement("笑嘻嘻", "118巷港式撈麵・牛肉撈麵 $130");
        menu::catalog() = originalCatalog_;
        std::filesystem::remove_all(dir_);
    }

    bool loginFirstStore() {
        store_account::StoreAccountStore accounts(menu::catalog());
        int skippedRows = 0;
        std::string error;
        if (!accounts.load(accountPath_, skippedRows, error) ||
            accounts.createAccount(1, "owner.one", "secret1") != store_account::Result::Ok) {
            return false;
        }
        std::istringstream input("1\nowner.one\nsecret1\n");
        std::ostringstream output;
        ui::Io io{input, output};
        return store_account::runStoreAccountScreen(io, accounts);
    }

    std::filesystem::path dir_;
    std::filesystem::path menuPath_;
    std::filesystem::path adsPath_;
    std::filesystem::path accountPath_;
    menu::StoreCatalog originalCatalog_;
};

}  // namespace

TEST_F(AdsTest, MissingFileCreatesEmptyAdvertisementFile) {
    ads::AdsStore store;
    std::string error;
    ASSERT_TRUE(store.load(adsPath_, menu::catalog(), error)) << error;
    EXPECT_FALSE(store.advertisement().has_value());
    EXPECT_TRUE(std::filesystem::exists(adsPath_));
}

TEST(AdsMessageTest, ValidatesVisibleContentAndDisplayWidth) {
    std::string twentySevenChinese;
    for (int i = 0; i < 27; ++i) {
        twentySevenChinese += "餐";
    }
    std::string twentyEightChinese = twentySevenChinese + "餐";
    EXPECT_TRUE(ads::isValidMessage(std::string(ads::MAX_MESSAGE_WIDTH, 'a')));
    EXPECT_TRUE(ads::isValidMessage(twentySevenChinese));
    EXPECT_FALSE(ads::isValidMessage(""));
    EXPECT_FALSE(ads::isValidMessage("   "));
    EXPECT_FALSE(ads::isValidMessage(std::string(ads::MAX_MESSAGE_WIDTH + 1, 'a')));
    EXPECT_FALSE(ads::isValidMessage(twentyEightChinese));
    EXPECT_FALSE(ads::isValidMessage("有|分隔符"));
    EXPECT_FALSE(ads::isValidMessage("含\n換行"));
}

TEST_F(AdsTest, PublishesPersistsAndRestrictsUnpublishingToOwner) {
    ads::AdsStore store;
    std::string error;
    ASSERT_TRUE(store.load(adsPath_, menu::catalog(), error)) << error;
    EXPECT_EQ(store.publish(99999, "無效店家", menu::catalog()), ads::Result::InvalidStore);
    ASSERT_EQ(store.publish(2, "新店廣告", menu::catalog()), ads::Result::Ok);
    EXPECT_EQ(store.unpublish(1), ads::Result::NotOwner);
    ASSERT_EQ(store.advertisement()->storeId, 2);

    ads::AdsStore reloaded;
    ASSERT_TRUE(reloaded.load(adsPath_, menu::catalog(), error)) << error;
    ASSERT_TRUE(reloaded.advertisement());
    EXPECT_EQ(reloaded.advertisement()->message, "新店廣告");
    EXPECT_EQ(reloaded.unpublish(2), ads::Result::Ok);
    EXPECT_FALSE(reloaded.advertisement().has_value());
}

// 前台和兩個後台視窗各自讀進廣告：前台 refresh() 看得到新廣告；
// 舊畫面的店家撤下廣告前會重新讀檔，不會把別家店剛發布的廣告撤掉
TEST_F(AdsTest, WindowsSeeEachOthersAdsAndDoNotUndoThem) {
    std::string error;
    ads::AdsStore front;
    ads::AdsStore shopA;
    ads::AdsStore shopB;
    ASSERT_TRUE(front.load(adsPath_, menu::catalog(), error)) << error;
    ASSERT_TRUE(shopA.load(adsPath_, menu::catalog(), error)) << error;
    ASSERT_TRUE(shopB.load(adsPath_, menu::catalog(), error)) << error;

    ASSERT_EQ(shopA.publish(2, "A 店廣告", menu::catalog()), ads::Result::Ok);
    EXPECT_FALSE(front.advertisement().has_value());
    EXPECT_TRUE(front.refresh());
    ASSERT_TRUE(front.advertisement());
    EXPECT_EQ(front.advertisement()->message, "A 店廣告");
    EXPECT_FALSE(front.refresh());  // 沒有再改過：不用重新讀

    ASSERT_EQ(shopB.publish(3, "B 店廣告", menu::catalog()), ads::Result::Ok);  // 單一版位，最新發布的取代
    EXPECT_EQ(shopA.unpublish(2), ads::Result::NotOwner);  // A 的畫面還以為是自己的廣告，重新讀檔後發現已被取代
    ads::AdsStore reloaded;
    ASSERT_TRUE(reloaded.load(adsPath_, menu::catalog(), error)) << error;
    ASSERT_TRUE(reloaded.advertisement());
    EXPECT_EQ(reloaded.advertisement()->storeId, 3);
}

TEST_F(AdsTest, CancellingReplacementKeepsCurrentAdvertisement) {
    ads::AdsStore store;
    std::string error;
    ASSERT_TRUE(store.load(adsPath_, menu::catalog(), error)) << error;
    ASSERT_EQ(store.publish(2, "原本廣告", menu::catalog()), ads::Result::Ok);
    ASSERT_TRUE(loginFirstStore());

    std::istringstream input("1\n0\n0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    ads::runAdsScreen(io, store, menu::catalog());

    ASSERT_TRUE(store.advertisement());
    EXPECT_EQ(store.advertisement()->storeId, 2);
    EXPECT_EQ(store.advertisement()->message, "原本廣告");
    EXPECT_NE(output.str().find("已取消"), std::string::npos);
}

TEST_F(AdsTest, ConfirmingReplacementPublishesForLoggedInStore) {
    ads::AdsStore store;
    std::string error;
    ASSERT_TRUE(store.load(adsPath_, menu::catalog(), error)) << error;
    ASSERT_EQ(store.publish(2, "原本廣告", menu::catalog()), ads::Result::Ok);
    ASSERT_TRUE(loginFirstStore());

    std::istringstream input("1\n1\n新文案\n0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    ads::runAdsScreen(io, store, menu::catalog());

    ASSERT_TRUE(store.advertisement());
    EXPECT_EQ(store.advertisement()->storeId, 1);
    EXPECT_EQ(store.advertisement()->message, "新文案");
    ASSERT_NE(menu::catalog().findStore(2), nullptr);
    EXPECT_NE(output.str().find(menu::catalog().findStore(2)->name), std::string::npos);
    ui::Hotkeys keys;
    const ui::Block frontend = ui::renderFrontend(keys);
    EXPECT_TRUE(std::any_of(frontend.begin(), frontend.end(),
                            [](const std::string& line) { return line.find("新文案") != std::string::npos; }));
}
