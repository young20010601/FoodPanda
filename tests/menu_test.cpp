#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "menu/menu.h"
#include "menu/screen.h"
#include "ui/app.h"
#include "ui/features.h"
#include "ui/widgets.h"

namespace {

// 每個測試用自己的暫存資料夾，跑完刪掉，不會碰到 repo 裡的 data/
class MenuFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        dir_ = std::filesystem::temp_directory_path() /
               ("foodpanda_menu_" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        std::filesystem::remove_all(dir_);
        path_ = dir_ / "data" / "stores.txt";
        ui::setLang(ui::Lang::Zh);
    }
    void TearDown() override {
        std::filesystem::remove_all(dir_);
        ui::setLang(ui::Lang::Zh);  // 有些測試會切到英文，測完切回來，免得影響其他測試
    }

    void writeFile(const std::string& content) {
        std::filesystem::create_directories(path_.parent_path());
        std::ofstream(path_) << content;
    }

    std::filesystem::path dir_;
    std::filesystem::path path_;
};

bool contains(const ui::Block& block, const std::string& text) {
    for (const auto& line : block) {
        if (line.find(text) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// 資料檔第一行：已匯入 n 家預設店家，指紋預設是目前的（模擬已經同步過、之後被使用者改過的檔案）
std::string headerLine(int n, const std::string& fingerprint = menu::defaultsFingerprint()) {
    return "#defaults|" + std::to_string(n) + (fingerprint.empty() ? "" : "|" + fingerprint) + "\n";
}

// 把 stores 寫成資料檔的格式；header 是負數時不寫第一行（模擬舊格式的檔案）
std::string serialize(const std::vector<common::Store>& stores, int header,
                      const std::string& fingerprint = menu::defaultsFingerprint()) {
    std::string text = header >= 0 ? headerLine(header, fingerprint) : "";
    for (const auto& s : stores) {
        text += "S|" + std::to_string(s.id) + "|" + s.name + "|" + s.category + "|" + s.area + "\n";
        for (const auto& item : s.items) {
            text += "I|" + std::to_string(s.id) + "|" + std::to_string(item.id) + "|" + item.name + "|" +
                    std::to_string(item.price) + "|" + std::to_string(item.stock) + "\n";
        }
    }
    return text;
}

// 預設店家的前 n 家，第 1 家第 1 道菜的價格改成 999（模擬使用者改過的資料）
std::vector<common::Store> firstDefaults(std::size_t n) {
    std::vector<common::Store> list(menu::defaultStores().begin(), menu::defaultStores().begin() + n);
    list[0].items[0].price = 999;
    return list;
}

const common::Store SAMPLE{7, "測試小館", "便當", "公館", {{701, "雞腿飯", 110, -1}, {702, "滷蛋", 15, 0}}};

}  // namespace

TEST(MenuNameTest, Validates) {
    EXPECT_TRUE(menu::isValidName("麥當勞"));
    EXPECT_TRUE(menu::isValidName("cama café"));
    EXPECT_TRUE(menu::isValidName("一二三四五六七八九十"));     // 寬度 20，剛好
    EXPECT_FALSE(menu::isValidName("一二三四五六七八九十一"));  // 寬度 22
    EXPECT_FALSE(menu::isValidName(""));
    EXPECT_FALSE(menu::isValidName("  "));
    EXPECT_FALSE(menu::isValidName("a|b"));
    EXPECT_TRUE(menu::isValidCategory("火鍋"));
    EXPECT_FALSE(menu::isValidCategory("小吃"));
}

TEST(DefaultStoresTest, FiftyStoresSpreadAcrossCategories) {
    const auto& stores = menu::defaultStores();
    ASSERT_EQ(stores.size(), 50u);
    std::map<std::string, int> perCategory;
    std::set<std::string> names;
    std::set<int> storeIds;
    std::set<int> itemIds;
    for (const auto& s : stores) {
        EXPECT_TRUE(menu::isValidName(s.name)) << s.name;
        EXPECT_TRUE(menu::isValidCategory(s.category)) << s.name;
        EXPECT_TRUE(menu::isValidName(s.area)) << s.name;
        EXPECT_TRUE(names.insert(s.name).second) << "店名重複：" << s.name;
        EXPECT_TRUE(storeIds.insert(s.id).second);
        EXPECT_GE(s.items.size(), 3u) << s.name;
        for (const auto& item : s.items) {
            EXPECT_TRUE(menu::isValidName(item.name)) << item.name;
            EXPECT_GT(item.price, 0) << item.name;
            EXPECT_LE(item.price, menu::MAX_PRICE);
            EXPECT_TRUE(itemIds.insert(item.id).second) << "餐點編號重複：" << item.id;
        }
        ++perCategory[s.category];
    }
    // 8 個種類都有，而且平均分配（每類 6～7 家）
    EXPECT_EQ(perCategory.size(), menu::categories().size());
    for (const auto& [category, count] : perCategory) {
        EXPECT_GE(count, 6) << category;
        EXPECT_LE(count, 7) << category;
    }
}

TEST_F(MenuFileTest, MissingFileCreatesDefaults) {
    menu::StoreCatalog catalog;
    EXPECT_EQ(catalog.load(path_), 0);
    EXPECT_TRUE(std::filesystem::exists(path_));
    EXPECT_EQ(catalog.stores().size(), 50u);
    ASSERT_NE(catalog.findStore("台一牛奶大王"), nullptr);
    EXPECT_EQ(catalog.findStore("台一牛奶大王")->category, "甜點");
}

TEST_F(MenuFileTest, SaveAndReloadKeepsEverything) {
    menu::StoreCatalog first;
    first.load(path_);
    menu::StoreCatalog second;
    EXPECT_EQ(second.load(path_), 0);
    ASSERT_EQ(second.stores().size(), first.stores().size());
    for (std::size_t i = 0; i < first.stores().size(); ++i) {
        const auto& a = first.stores()[i];
        const auto& b = second.stores()[i];
        EXPECT_EQ(a.id, b.id);
        EXPECT_EQ(a.name, b.name);
        EXPECT_EQ(a.category, b.category);
        EXPECT_EQ(a.area, b.area);
        ASSERT_EQ(a.items.size(), b.items.size());
        for (std::size_t j = 0; j < a.items.size(); ++j) {
            EXPECT_EQ(a.items[j].id, b.items[j].id);
            EXPECT_EQ(a.items[j].name, b.items[j].name);
            EXPECT_EQ(a.items[j].price, b.items[j].price);
            EXPECT_EQ(a.items[j].stock, b.items[j].stock);
        }
    }
}

TEST_F(MenuFileTest, SkipsBrokenLines) {
    writeFile(headerLine(50) +           // 預設店家都匯入過了，不會再補
              "S|1|好吃店|便當|公館\r\n"     // Windows 換行也要能讀
              "I|1|101|雞腿飯|110|-1\n"
              "I|1|102|售完的菜|50|0\n"
              "\n"                          // 空行不算錯
              "亂七八糟\n"                  // 1 不認得的開頭
              "S|2|壞種類店|小吃|公館\n"    // 2 種類不對
              "S|1|重複編號店|便當|公館\n"  // 3 店家編號重複
              "S|3|好吃店|麵食|公館\n"      // 4 店名重複
              "S|4|少欄位|便當\n"           // 5 欄位不夠
              "I|9|901|沒有這家店|50|-1\n"  // 6 店家不存在
              "I|1|101|重複編號|50|-1\n"    // 7 餐點編號重複
              "I|1|103|免費|0|-1\n"         // 8 價格要大於 0
              "I|1|104|價格錯|abc|-1\n"     // 9 價格不是數字
              "I|1|105|庫存錯|50|-2\n"      // 10 庫存不能小於 -1
              "S|5|麵店|麵食|溫州街\n"
              "I|5|501|麻醬麵|60|-1\n");
    menu::StoreCatalog catalog;
    EXPECT_EQ(catalog.load(path_), 10);
    ASSERT_EQ(catalog.stores().size(), 2u);
    const common::Store* store = catalog.findStore(1);
    ASSERT_NE(store, nullptr);
    EXPECT_EQ(store->name, "好吃店");
    ASSERT_EQ(store->items.size(), 2u);
    EXPECT_EQ(store->items[1].stock, 0);
    EXPECT_EQ(catalog.findStore("麵店")->items.size(), 1u);
}

TEST_F(MenuFileTest, NewFileRecordsDefaultCount) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    std::ifstream file(path_);
    std::string first;
    std::getline(file, first);
    EXPECT_EQ(first, "#defaults|50|" + menu::defaultsFingerprint());
}

TEST_F(MenuFileTest, AddsStoresAppendedToDefaultTable) {
    // 檔案是程式只有 48 家預設店時建立的；現在表裡有 50 家，後 2 家要自動補上
    writeFile(serialize(firstDefaults(48), 48));
    menu::StoreCatalog catalog;
    EXPECT_EQ(catalog.load(path_), 0);
    ASSERT_EQ(catalog.stores().size(), 50u);
    EXPECT_EQ(catalog.stores()[0].items[0].price, 999);  // 原本的資料不被覆蓋
    EXPECT_NE(catalog.findStore(menu::defaultStores()[49].name), nullptr);

    // 補完會存檔，重新讀不會再補第二次
    menu::StoreCatalog reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    EXPECT_EQ(reloaded.stores().size(), 50u);
}

TEST_F(MenuFileTest, DeletedDefaultStoreIsNotRestored) {
    auto stores = firstDefaults(50);
    stores.erase(stores.begin() + 2);  // 第 3 家被刪掉了
    writeFile(serialize(stores, 50));
    menu::StoreCatalog catalog;
    catalog.load(path_);
    EXPECT_EQ(catalog.stores().size(), 49u);
    EXPECT_EQ(catalog.findStore(3), nullptr);
}

TEST_F(MenuFileTest, OldFileWithoutHeaderGetsNoDuplicates) {
    // 這個功能加入前建立的檔案沒有第一行記錄：已經有的店不重複加，並補上記錄
    writeFile(serialize(firstDefaults(50), -1));
    menu::StoreCatalog catalog;
    EXPECT_EQ(catalog.load(path_), 0);
    EXPECT_EQ(catalog.stores().size(), 50u);
    EXPECT_EQ(catalog.stores()[0].items[0].price, 999);
    std::ifstream file(path_);
    std::string first;
    std::getline(file, first);
    EXPECT_EQ(first, "#defaults|50|" + menu::defaultsFingerprint());
}

TEST_F(MenuFileTest, NewDefaultWithTakenIdIsSkipped) {
    // 第 50 號已經被別的店用掉（例如之後後台自己新增的店），預設的第 50 家就不補，免得編號打架
    auto stores = firstDefaults(49);
    stores.push_back({50, "自己開的店", "便當", "公館", {{5001, "招牌飯", 100, -1}}});
    writeFile(serialize(stores, 49));
    menu::StoreCatalog catalog;
    catalog.load(path_);
    EXPECT_EQ(catalog.stores().size(), 50u);
    ASSERT_NE(catalog.findStore(50), nullptr);
    EXPECT_EQ(catalog.findStore(50)->name, "自己開的店");
}

TEST(DefaultStoresTest, FingerprintIsSixteenHexDigits) {
    const std::string fp = menu::defaultsFingerprint();
    ASSERT_EQ(fp.size(), 16u);
    EXPECT_EQ(fp.find_first_not_of("0123456789abcdef"), std::string::npos);
    EXPECT_EQ(menu::defaultsFingerprint(), fp);
}

TEST_F(MenuFileTest, SameFingerprintKeepsEdits) {
    // 預設店家沒改過：檔案裡被改過的價格維持原樣
    writeFile(serialize(firstDefaults(50), 50));
    menu::StoreCatalog catalog;
    catalog.load(path_);
    EXPECT_EQ(catalog.stores()[0].items[0].price, 999);
}

TEST_F(MenuFileTest, ChangedDefaultsAreSynced) {
    // 檔案是舊版預設資料建立的（指紋不同）：第 1 家的價格、笑嘻嘻的餐點都要更新成最新的預設資料
    auto stores = firstDefaults(50);
    for (auto& s : stores) {
        if (s.name == "笑嘻嘻") {
            s.items = {{s.id * 100 + 1, "招牌乾麵", 50, -1}};
        }
    }
    writeFile(serialize(stores, 50, "0000000000000000"));
    menu::StoreCatalog catalog;
    EXPECT_EQ(catalog.load(path_), 0);
    ASSERT_EQ(catalog.stores().size(), 50u);
    EXPECT_EQ(catalog.stores()[0].items[0].price, menu::defaultStores()[0].items[0].price);
    const common::Store* xiaoxixi = catalog.findStore("笑嘻嘻");
    ASSERT_NE(xiaoxixi, nullptr);
    ASSERT_FALSE(xiaoxixi->items.empty());
    EXPECT_EQ(xiaoxixi->items[0].name, "牛肉撈麵");

    // 同步完會存檔並記下新的指紋
    std::ifstream file(path_);
    std::string first;
    std::getline(file, first);
    EXPECT_EQ(first, "#defaults|50|" + menu::defaultsFingerprint());
}

TEST_F(MenuFileTest, OldHeaderWithoutFingerprintIsSynced) {
    // 這個功能加入前建立的檔案第一行只有 #defaults|50：視為舊資料，同步一次
    writeFile(serialize(firstDefaults(50), 50, ""));
    menu::StoreCatalog catalog;
    catalog.load(path_);
    EXPECT_EQ(catalog.stores()[0].items[0].price, menu::defaultStores()[0].items[0].price);
}

TEST_F(MenuFileTest, SyncKeepsDeletedAndOwnStores) {
    // 同步時：被刪掉的第 3 家不補回來，自己新增的店（不在預設表裡）不動
    auto stores = firstDefaults(50);
    stores.erase(stores.begin() + 2);
    stores.push_back({99, "自己開的店", "便當", "公館", {{9901, "招牌飯", 100, -1}}});
    writeFile(serialize(stores, 50, "0000000000000000"));
    menu::StoreCatalog catalog;
    catalog.load(path_);
    EXPECT_EQ(catalog.stores().size(), 50u);
    EXPECT_EQ(catalog.findStore(3), nullptr);
    ASSERT_NE(catalog.findStore(99), nullptr);
    EXPECT_EQ(catalog.findStore(99)->items[0].price, 100);
}

TEST_F(MenuFileTest, SyncSkipsStoreWhoseNameIsTaken) {
    // 第 1 家在檔案裡叫別的名字，而預設的店名被另一家店用掉了：第 1 家不更新，免得店名重複
    auto stores = firstDefaults(50);
    const std::string defaultName = stores[0].name;
    stores[0].name = "舊店名";
    stores.push_back({99, defaultName, "便當", "公館", {{9901, "招牌飯", 100, -1}}});
    writeFile(serialize(stores, 50, "0000000000000000"));
    menu::StoreCatalog catalog;
    catalog.load(path_);
    ASSERT_NE(catalog.findStore(1), nullptr);
    EXPECT_EQ(catalog.findStore(1)->name, "舊店名");
    EXPECT_EQ(catalog.findStore(1)->items[0].price, 999);
    EXPECT_EQ(catalog.findStore(99)->name, defaultName);
}

TEST_F(MenuFileTest, EmptyFileHasNoStores) {
    writeFile(headerLine(50));  // 預設店家都匯入過、之後全部被刪掉
    menu::StoreCatalog catalog;
    EXPECT_EQ(catalog.load(path_), 0);
    EXPECT_TRUE(catalog.stores().empty());
    ui::Hotkeys keys;
    EXPECT_TRUE(contains(menu::renderStoreList(catalog, keys), "目前沒有任何店家"));
    EXPECT_EQ(keys.size(), 0u);
}

TEST_F(MenuFileTest, FindAndFilterStores) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    EXPECT_EQ(catalog.findStore("不存在的店"), nullptr);
    EXPECT_EQ(catalog.findStore(999), nullptr);
    const auto hotpot = catalog.storesIn("火鍋");
    EXPECT_GE(hotpot.size(), 6u);
    for (const auto* s : hotpot) {
        EXPECT_EQ(s->category, "火鍋");
    }
    EXPECT_TRUE(catalog.storesIn("小吃").empty());
}

TEST(MenuScreenTest, SoldOutItemHasNoButton) {
    ui::Hotkeys keys;
    const auto screen = menu::renderMenu(SAMPLE, keys);
    EXPECT_EQ(keys.size(), 1u);  // 只有雞腿飯可以點
    EXPECT_TRUE(contains(screen, "售完"));
    EXPECT_TRUE(contains(screen, "$110"));
    for (const auto& line : screen) {
        EXPECT_EQ(ui::displayWidth(line), 60u) << line;
    }
}

TEST(MenuScreenTest, PressingItemOpensCartWithStoreAndItem) {
    std::string opened;
    ui::registerFeature(ui::Feature::Cart, [&opened](ui::Io&) { opened = ui::selectedItem(); });
    ui::Hotkeys keys;
    menu::renderMenu(SAMPLE, keys);
    std::istringstream in;
    std::ostringstream out;
    ui::Io io{in, out};
    EXPECT_TRUE(keys.press(io, 1));
    EXPECT_EQ(opened, "測試小館｜雞腿飯");
    // opened 是區域變數，換成不做事的版本，免得之後的測試按到購物車時用到它
    ui::registerFeature(ui::Feature::Cart, [](ui::Io&) {});
}

TEST_F(MenuFileTest, StoreListFitsAndHasEveryStore) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    for (const auto lang : {ui::Lang::Zh, ui::Lang::En}) {
        ui::setLang(lang);
        ui::Hotkeys keys;
        const auto screen = menu::renderStoreList(catalog, keys, "椰林雞腿便當");
        EXPECT_EQ(keys.size(), 50u);
        for (const auto& line : screen) {
            EXPECT_EQ(ui::displayWidth(line), 92u) << line;
        }
    }
}

TEST_F(MenuFileTest, MenuFitsForEveryDefaultStore) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    for (const auto& store : catalog.stores()) {
        ui::Hotkeys keys;
        for (const auto& line : menu::renderMenu(store, keys)) {
            EXPECT_EQ(ui::displayWidth(line), 60u) << store.name << "：" << line;
        }
    }
}

TEST_F(MenuFileTest, KnownStoreOpensMenuDirectly) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    menu::runMenu(io, catalog, "麥當勞");
    EXPECT_NE(out.str().find("大麥克"), std::string::npos);
    EXPECT_EQ(out.str().find("所有店家"), std::string::npos);
}

TEST_F(MenuFileTest, UnknownStoreShowsListThenMenu) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    // 找不到店 → 店家列表；打錯一次，選第 1 家（悟饕池上飯包）看菜單，再一路返回
    std::istringstream in("abc\n1\n0\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    menu::runMenu(io, catalog, "椰林雞腿便當");
    EXPECT_NE(out.str().find("找不到「椰林雞腿便當」"), std::string::npos);
    EXPECT_NE(out.str().find("池上飯包"), std::string::npos);
}

TEST_F(MenuFileTest, EofDoesNotHang) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    std::istringstream in("");
    std::ostringstream out;
    ui::Io io{in, out};
    menu::runMenu(io, catalog, "");
    EXPECT_NE(out.str().find("所有店家"), std::string::npos);
}

TEST_F(MenuFileTest, HomeCardsUseRealStores) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    const auto cards = menu::homeCards(catalog);
    ASSERT_EQ(cards.size(), 3u);
    for (const auto& card : cards) {
        EXPECT_NE(catalog.findStore(card.name), nullptr) << card.name;  // 點下去一定找得到菜單
        EXPECT_EQ(card.reviews, 0);                                      // 還沒有評論功能，不放假星等
        EXPECT_GT(card.minutes, 0);
        EXPECT_GT(card.distanceM, 0);
    }
    EXPECT_EQ(catalog.findStore(cards[0].name)->category, "便當");
    EXPECT_EQ(catalog.findStore(cards[1].name)->category, "麵食");
    EXPECT_EQ(catalog.findStore(cards[2].name)->category, "飲料");
}

TEST_F(MenuFileTest, HomeCardsSkipMissingCategories) {
    writeFile(headerLine(50) + "S|1|麵店|麵食|溫州街\nI|1|101|麻醬麵|60|-1\n");
    menu::StoreCatalog catalog;
    catalog.load(path_);
    const auto cards = menu::homeCards(catalog);
    ASSERT_EQ(cards.size(), 1u);
    EXPECT_EQ(cards[0].name, "麵店");
    EXPECT_EQ(cards[0].distanceM, 600);
}

TEST_F(MenuFileTest, HomeShowsRealStoresAndOpensMenu) {
    menu::registerMenuFeature(path_);
    ui::Hotkeys keys;
    bool found = false;
    for (const auto& line : ui::renderFrontend(keys)) {
        if (line.find("悟饕池上飯包") != std::string::npos) {
            found = true;
            EXPECT_EQ(line.find("椰林雞腿便當"), std::string::npos);
        }
    }
    EXPECT_TRUE(found);
    ui::Hotkeys keys2;
    EXPECT_TRUE(contains(ui::renderFrontend(keys2), "尚無評論"));
    EXPECT_FALSE(contains(ui::renderFrontend(keys2), "0.0"));

    // 入口 → 前台 → 按 16（第一張推薦卡）→ 直接看到菜單，不會出現「找不到」
    std::istringstream in("1\n16\n0\n0\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runApp(io);
    EXPECT_NE(out.str().find("池上飯包"), std::string::npos);
    EXPECT_EQ(out.str().find("找不到"), std::string::npos);
}

TEST_F(MenuFileTest, HomeAdOpensXiaoxixiMenu) {
    menu::registerMenuFeature(path_);
    // 入口 → 前台 → 按 33（廣告）→ 直接看到笑嘻嘻的菜單 → 一路返回
    std::istringstream in("1\n33\n0\n0\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runApp(io);
    EXPECT_NE(out.str().find("📍 118巷 · 麵食"), std::string::npos);  // 笑嘻嘻菜單的第一行（框線有顏色碼，不能直接找標題）
    EXPECT_NE(out.str().find("牛肉撈麵"), std::string::npos);
    EXPECT_EQ(out.str().find("找不到"), std::string::npos);
}

TEST_F(MenuFileTest, FeatureRegisteredFromHome) {
    menu::registerMenuFeature(path_);
    EXPECT_TRUE(ui::isRegistered(ui::Feature::Menu));
    EXPECT_EQ(menu::catalog().stores().size(), 50u);
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::openFeature(io, ui::Feature::Menu, "台一牛奶大王");
    EXPECT_NE(out.str().find("芒果牛奶冰"), std::string::npos);
}
