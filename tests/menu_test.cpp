#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <functional>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "menu/menu.h"
#include "account/account.h"
#include "cart/screen.h"
#include "customer_orders/screen.h"
#include "payment/screen.h"
#include "common/safe_file.h"
#include "menu/screen.h"
#include "review/review.h"
#include "review/screen.h"
#include "schedule/schedule.h"
#include "store_account/screen.h"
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

class StandardStreamRedirect {
public:
    StandardStreamRedirect(std::istream& input, std::ostream& output)
        : inputBuffer_(std::cin.rdbuf(input.rdbuf())), outputBuffer_(std::cout.rdbuf(output.rdbuf())) {}

    ~StandardStreamRedirect() {
        std::cin.rdbuf(inputBuffer_);
        std::cout.rdbuf(outputBuffer_);
    }

private:
    std::streambuf* inputBuffer_;
    std::streambuf* outputBuffer_;
};

class BackendAccessReset {
public:
    ~BackendAccessReset() { ui::setBackendAccessHandlers({}, {}); }
};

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

TEST_F(MenuFileTest, AddedItemShowsOnMenuRightAwayAndIsSaved) {
    // 後台新增餐點：前台下次畫菜單就看得到，重新開程式也還在
    menu::StoreCatalog catalog;
    catalog.load(path_);
    const common::Store* shop = catalog.findStore("笑嘻嘻");
    ASSERT_NE(shop, nullptr);
    const int storeId = shop->id;
    const std::size_t before = shop->items.size();
    EXPECT_FALSE(catalog.isEdited(storeId));

    EXPECT_EQ(catalog.addItem(storeId, "叉燒炒麵", 110), menu::EditResult::Ok);
    shop = catalog.findStore(storeId);
    ASSERT_EQ(shop->items.size(), before + 1);
    EXPECT_EQ(shop->items.back().name, "叉燒炒麵");
    EXPECT_EQ(shop->items.back().id, storeId * 100 + static_cast<int>(before) + 1);  // 接在最後一個序號後面
    EXPECT_EQ(shop->items.back().stock, -1);
    EXPECT_TRUE(catalog.isEdited(storeId));
    ui::Hotkeys keys;
    EXPECT_TRUE(contains(menu::renderMenu(*shop, keys), "叉燒炒麵"));
    EXPECT_EQ(keys.size(), before + 1);

    menu::StoreCatalog reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    ASSERT_NE(reloaded.findStore(storeId), nullptr);
    EXPECT_EQ(reloaded.findStore(storeId)->items.back().name, "叉燒炒麵");
    EXPECT_TRUE(reloaded.isEdited(storeId));
    EXPECT_FALSE(reloaded.isEdited(1));
}

TEST_F(MenuFileTest, TakeStockIsAllOrNothingAndCanBeReturned) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    const int limited = catalog.findStore(1)->items[0].id;
    const int unlimited = catalog.findStore(1)->items[1].id;
    ASSERT_EQ(catalog.setStock(limited, 2), menu::EditResult::Ok);
    ASSERT_EQ(catalog.setStock(unlimited, -1), menu::EditResult::Ok);

    EXPECT_EQ(catalog.takeStock({{unlimited, 5}, {limited, 3}}), menu::EditResult::OutOfStock);
    EXPECT_EQ(catalog.findItem(limited)->stock, 2);  // 有一道不夠就整批不扣
    EXPECT_EQ(catalog.takeStock({{unlimited, 5}, {limited, 2}}), menu::EditResult::Ok);
    EXPECT_EQ(catalog.findItem(limited)->stock, 0);
    EXPECT_EQ(catalog.findItem(unlimited)->stock, -1);  // 不限量的不扣
    EXPECT_EQ(catalog.takeStock({{limited, -2}}), menu::EditResult::Ok);  // 付款失敗退回
    EXPECT_EQ(catalog.findItem(limited)->stock, 2);
    EXPECT_EQ(catalog.takeStock({{99999, 1}}), menu::EditResult::OutOfStock);

    menu::StoreCatalog reloaded;  // 有存進檔案
    reloaded.load(path_);
    EXPECT_EQ(reloaded.findItem(limited)->stock, 2);
}

TEST_F(MenuFileTest, EditPriceStockNameAndRemove) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    const common::Store* shop = catalog.findStore(1);
    const int first = shop->items[0].id;
    const int second = shop->items[1].id;

    EXPECT_EQ(catalog.setPrice(first, 120), menu::EditResult::Ok);
    EXPECT_EQ(catalog.renameItem(first, "招牌飯包"), menu::EditResult::Ok);
    EXPECT_EQ(catalog.setStock(second, 0), menu::EditResult::Ok);  // 售完
    ASSERT_NE(catalog.findItem(first), nullptr);
    EXPECT_EQ(catalog.findItem(first)->price, 120);
    EXPECT_EQ(catalog.findItem(first)->name, "招牌飯包");

    // 前台菜單：改過的名稱和價格馬上出現，售完的那道沒有號碼
    ui::Hotkeys keys;
    const ui::Block screen = menu::renderMenu(*catalog.findStore(1), keys);
    EXPECT_TRUE(contains(screen, "招牌飯包"));
    EXPECT_TRUE(contains(screen, "$120"));
    EXPECT_TRUE(contains(screen, "售完"));
    EXPECT_EQ(keys.size(), catalog.findStore(1)->items.size() - 1);

    EXPECT_EQ(catalog.setStock(second, 5), menu::EditResult::Ok);  // 補貨
    EXPECT_EQ(catalog.findItem(second)->stock, 5);
    EXPECT_EQ(catalog.removeItem(second), menu::EditResult::Ok);
    EXPECT_EQ(catalog.findItem(second), nullptr);

    menu::StoreCatalog reloaded;
    reloaded.load(path_);
    EXPECT_EQ(reloaded.findItem(first)->name, "招牌飯包");
    EXPECT_EQ(reloaded.findItem(second), nullptr);
}

// 兩個後台視窗各自讀進菜單後，各改不同店家的餐點：兩邊的修改都在；前台 refresh() 後看得到
TEST_F(MenuFileTest, TwoWindowsEditingKeepBothChangesAndFrontendSeesThem) {
    menu::StoreCatalog front;
    menu::StoreCatalog shopA;
    menu::StoreCatalog shopB;
    front.load(path_);
    shopA.load(path_);
    shopB.load(path_);
    const int itemA = shopA.findStore(1)->items[0].id;
    const int itemB = shopB.findStore(2)->items[0].id;

    EXPECT_EQ(shopA.setPrice(itemA, 123), menu::EditResult::Ok);
    EXPECT_EQ(shopB.setStock(itemB, 0), menu::EditResult::Ok);  // shopB 改之前先重新讀，不會把 A 改的價格蓋回去
    EXPECT_EQ(shopB.findItem(itemA)->price, 123);

    EXPECT_NE(front.findItem(itemA)->price, 123);
    front.refresh();
    EXPECT_EQ(front.findItem(itemA)->price, 123);
    EXPECT_EQ(front.findItem(itemB)->stock, 0);

    // 4 個執行緒同時在同一家店新增餐點：每道都在、編號不重複
    std::vector<std::thread> windows;
    for (int w = 0; w < 4; ++w) {
        windows.emplace_back([this, w] {
            menu::StoreCatalog window;
            window.load(path_);
            for (int i = 0; i < 3; ++i) {
                EXPECT_EQ(window.addItem(3, "新品" + std::to_string(w) + std::to_string(i), 50),
                          menu::EditResult::Ok);
            }
        });
    }
    for (auto& window : windows) {
        window.join();
    }
    menu::StoreCatalog reloaded;
    reloaded.load(path_);
    std::set<int> ids;
    int added = 0;
    for (const auto& item : reloaded.findStore(3)->items) {
        ids.insert(item.id);
        added += item.name.rfind("新品", 0) == 0 ? 1 : 0;
    }
    EXPECT_EQ(added, 12);
    EXPECT_EQ(ids.size(), reloaded.findStore(3)->items.size());
    EXPECT_EQ(reloaded.findItem(itemA)->price, 123);
}

TEST_F(MenuFileTest, MenuEditFeatureAddsItemForStorefront) {
    writeFile(headerLine(50) + "S|7|測試小館|便當|公館\nI|7|701|雞腿飯|110|-1\n"
                               "S|8|別家店|麵食|溫州街\nI|8|801|他店餐點|80|-1\n");
    BackendAccessReset reset;
    menu::registerMenuFeature(path_);
    store_account::registerStoreAccountFeature(dir_ / "data" / "store_accounts.txt");

    std::istringstream input("1\nstore7\n" + store_account::defaultPassword(7) + "\n2\n120\n4\n新菜\n2\n1\n改名菜\n2\n125\n3\n0\n0\n0\n");
    std::ostringstream output;
    StandardStreamRedirect redirect(input, output);
    ui::Io io{std::cin, std::cout};
    ui::openFeature(io, ui::Feature::MenuEdit);

    const common::MenuItem* added = menu::catalog().findItem(702);
    ASSERT_NE(added, nullptr);
    EXPECT_EQ(added->name, "改名菜");
    EXPECT_EQ(added->price, 125);
    EXPECT_EQ(added->stock, 0);
    EXPECT_EQ(menu::catalog().findItem(801)->price, 80);
    EXPECT_EQ(output.str().find("他店餐點"), std::string::npos);
    ui::Hotkeys keys;
    const ui::Block storefront = menu::renderMenu(*menu::catalog().findStore(7), keys);
    EXPECT_TRUE(contains(storefront, "改名菜"));
    EXPECT_TRUE(contains(storefront, "$125"));
    EXPECT_TRUE(contains(storefront, "售完"));
    EXPECT_EQ(keys.size(), 1u);

    menu::StoreCatalog reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    ASSERT_NE(reloaded.findItem(702), nullptr);
    EXPECT_EQ(reloaded.findItem(702)->name, "改名菜");
    EXPECT_EQ(reloaded.findItem(702)->price, 125);
    EXPECT_EQ(reloaded.findItem(702)->stock, 0);
}

TEST_F(MenuFileTest, MenuEditCanCancelPermanentDeletion) {
    writeFile(headerLine(50) + "S|7|測試小館|便當|公館\nI|7|701|雞腿飯|110|-1\n");
    BackendAccessReset reset;
    menu::registerMenuFeature(path_);
    store_account::registerStoreAccountFeature(dir_ / "data" / "store_accounts.txt");

    std::istringstream input("1\nstore7\n" + store_account::defaultPassword(7) + "\n1\n4\n0\n0\n0\n");
    std::ostringstream output;
    StandardStreamRedirect redirect(input, output);
    ui::Io io{std::cin, std::cout};
    ui::openFeature(io, ui::Feature::MenuEdit);

    EXPECT_NE(menu::catalog().findItem(701), nullptr);
    EXPECT_NE(output.str().find("已取消刪除"), std::string::npos);
}

TEST_F(MenuFileTest, MenuEditConfirmsPermanentDeletion) {
    writeFile(headerLine(50) + "S|7|測試小館|便當|公館\nI|7|701|雞腿飯|110|-1\n");
    BackendAccessReset reset;
    menu::registerMenuFeature(path_);
    store_account::registerStoreAccountFeature(dir_ / "data" / "store_accounts.txt");

    std::istringstream input("1\nstore7\n" + store_account::defaultPassword(7) + "\n1\n4\n1\n0\n0\n");
    std::ostringstream output;
    StandardStreamRedirect redirect(input, output);
    ui::Io io{std::cin, std::cout};
    ui::openFeature(io, ui::Feature::MenuEdit);

    EXPECT_EQ(menu::catalog().findItem(701), nullptr);
    menu::StoreCatalog reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    EXPECT_EQ(reloaded.findItem(701), nullptr);
}

TEST_F(MenuFileTest, InvalidEditsChangeNothing) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    const common::Store* shop = catalog.findStore(1);
    const int item = shop->items[0].id;
    const std::string otherName = shop->items[1].name;
    using menu::EditResult;
    EXPECT_EQ(catalog.addItem(999, "新菜", 100), EditResult::NoSuchStore);
    EXPECT_EQ(catalog.addItem(1, "", 100), EditResult::BadName);
    EXPECT_EQ(catalog.addItem(1, "有|分隔", 100), EditResult::BadName);
    EXPECT_EQ(catalog.addItem(1, "超級無敵霹靂好吃的雞腿便當", 100), EditResult::BadName);  // 超過 10 個中文字
    EXPECT_EQ(catalog.addItem(1, "新菜", 0), EditResult::BadPrice);
    EXPECT_EQ(catalog.addItem(1, "新菜", menu::MAX_PRICE + 1), EditResult::BadPrice);
    EXPECT_EQ(catalog.addItem(1, "新菜", 100, -2), EditResult::BadStock);
    EXPECT_EQ(catalog.addItem(1, otherName, 100), EditResult::DuplicateName);
    EXPECT_EQ(catalog.renameItem(item, otherName), EditResult::DuplicateName);
    EXPECT_EQ(catalog.renameItem(item, " "), EditResult::BadName);
    EXPECT_EQ(catalog.setPrice(item, -5), EditResult::BadPrice);
    EXPECT_EQ(catalog.setStock(item, -2), EditResult::BadStock);
    for (const auto r : {catalog.setPrice(99999, 10), catalog.setStock(99999, 1), catalog.renameItem(99999, "x"),
                         catalog.removeItem(99999)}) {
        EXPECT_EQ(r, EditResult::NoSuchItem);
    }
    EXPECT_FALSE(catalog.isEdited(1));
    EXPECT_EQ(catalog.findStore(1)->items.size(), menu::defaultStores()[0].items.size());
    EXPECT_EQ(catalog.findItem(item)->price, menu::defaultStores()[0].items[0].price);
    // 每種結果都有說明文字
    for (const auto r : {EditResult::Ok, EditResult::NoSuchStore, EditResult::NoSuchItem, EditResult::BadName,
                         EditResult::BadPrice, EditResult::BadStock, EditResult::DuplicateName, EditResult::Full}) {
        EXPECT_FALSE(menu::editMessage(r).empty());
    }
}

TEST_F(MenuFileTest, StoreWithoutFreeItemNumberIsFull) {
    // 序號已經用到 99，不能再新增
    writeFile(headerLine(50) + "S|7|測試小館|便當|公館\nI|7|799|最後一道|100|-1\n");
    menu::StoreCatalog catalog;
    catalog.load(path_);
    EXPECT_EQ(catalog.addItem(7, "新菜", 100), menu::EditResult::Full);
}

TEST_F(MenuFileTest, EditedStoreIsNotOverwrittenBySync) {
    // 第 1 家在後台改過（E|1），第 2 家沒改過；預設店家表變了（指紋不同）：
    // 第 1 家保留店家改的價格，第 2 家照常同步成最新的預設資料
    auto stores = firstDefaults(50);  // 第 1 家第 1 道是 999
    stores[1].items[0].price = 888;
    writeFile(serialize(stores, 50, "0000000000000000") + "E|1\nE|888\n");  // E|888 店家不存在，略過
    menu::StoreCatalog catalog;
    EXPECT_EQ(catalog.load(path_), 1);
    EXPECT_EQ(catalog.findStore(1)->items[0].price, 999);
    EXPECT_EQ(catalog.findStore(2)->items[0].price, menu::defaultStores()[1].items[0].price);
    EXPECT_TRUE(catalog.isEdited(1));
    EXPECT_FALSE(catalog.isEdited(2));
}

TEST_F(MenuFileTest, EditViaGlobalCatalogShowsOnFrontend) {
    // 後台和前台共用 menu::catalog()：後台改了，前台從首頁點進菜單就是新的
    menu::registerMenuFeature(path_);
    const common::Store* shop = menu::catalog().findStore("笑嘻嘻");
    ASSERT_NE(shop, nullptr);
    ASSERT_EQ(menu::catalog().addItem(shop->id, "後台新菜", 99), menu::EditResult::Ok);
    std::istringstream in("1\n34\n0\n0\n0\n");  // 前台 → 廣告（笑嘻嘻，首頁多了 📩 店家訊息後是 34）→ 返回
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runApp(io);
    EXPECT_NE(out.str().find("後台新菜"), std::string::npos);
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
        EXPECT_EQ(ui::displayWidth(line), ui::screenWidth()) << line;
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
            EXPECT_EQ(ui::displayWidth(line), ui::screenWidth()) << line;
        }
    }
}

TEST_F(MenuFileTest, MenuFitsForEveryDefaultStore) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    for (const auto& store : catalog.stores()) {
        ui::Hotkeys keys;
        for (const auto& line : menu::renderMenu(store, keys)) {
            EXPECT_EQ(ui::displayWidth(line), ui::screenWidth()) << store.name << "：" << line;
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
    // 入口 → 前台 → 按 34（廣告；首頁多了 📩 店家訊息，號碼往後一號）→ 直接看到笑嘻嘻的菜單 → 一路返回
    std::istringstream in("1\n34\n0\n0\n0\n");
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

// ── 特價 ──

TEST_F(MenuFileTest, SalePriceBecomesPriceAndFrontendShowsOriginal) {
    // 前台畫菜單用全域的 menu::catalog() 查原價，所以這裡用全域的資料
    menu::catalog().load(path_);
    const int item = menu::catalog().findStore(1)->items[0].id;
    const int original = menu::catalog().findItem(item)->price;
    EXPECT_EQ(menu::catalog().originalPrice(item), std::nullopt);

    ASSERT_EQ(menu::catalog().setSalePrice(item, original - 10), menu::EditResult::Ok);
    // price 直接變成特價：購物車、訂單讀 price 就會收特價
    EXPECT_EQ(menu::catalog().findItem(item)->price, original - 10);
    EXPECT_EQ(menu::catalog().originalPrice(item), original);
    EXPECT_TRUE(menu::catalog().isEdited(1));

    ui::Hotkeys keys;
    const ui::Block screen = menu::renderMenu(*menu::catalog().findStore(1), keys);
    EXPECT_TRUE(contains(screen, "$" + std::to_string(original - 10)));
    EXPECT_TRUE(contains(screen, "原價$" + std::to_string(original)));
    EXPECT_EQ(keys.size(), menu::catalog().findStore(1)->items.size());  // 特價品照樣可以點
    for (const auto& line : screen) {
        EXPECT_EQ(ui::displayWidth(line), ui::screenWidth()) << line;
    }

    // 已經在特價時再改特價：原價不變，上限仍是原價減 1
    EXPECT_EQ(menu::catalog().setSalePrice(item, original - 20), menu::EditResult::Ok);
    EXPECT_EQ(menu::catalog().originalPrice(item), original);
    EXPECT_EQ(menu::catalog().setSalePrice(item, original - 15), menu::EditResult::Ok);  // 比目前特價高也可以

    // 取消特價：恢復原價；再取消一次什麼都不做
    EXPECT_EQ(menu::catalog().clearSale(item), menu::EditResult::Ok);
    EXPECT_EQ(menu::catalog().findItem(item)->price, original);
    EXPECT_EQ(menu::catalog().originalPrice(item), std::nullopt);
    EXPECT_EQ(menu::catalog().clearSale(item), menu::EditResult::Ok);
    EXPECT_EQ(menu::catalog().findItem(item)->price, original);
    ui::Hotkeys again;
    EXPECT_FALSE(contains(menu::renderMenu(*menu::catalog().findStore(1), again), "原價"));
}

TEST_F(MenuFileTest, InvalidSalePriceChangesNothing) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    const int item = catalog.findStore(1)->items[0].id;
    const int original = catalog.findItem(item)->price;
    using menu::EditResult;
    EXPECT_EQ(catalog.setSalePrice(item, 0), EditResult::BadSalePrice);
    EXPECT_EQ(catalog.setSalePrice(item, -1), EditResult::BadSalePrice);
    EXPECT_EQ(catalog.setSalePrice(item, original), EditResult::BadSalePrice);
    EXPECT_EQ(catalog.setSalePrice(item, original + 1), EditResult::BadSalePrice);
    EXPECT_EQ(catalog.setSalePrice(99999, 1), EditResult::NoSuchItem);
    EXPECT_EQ(catalog.clearSale(99999), EditResult::NoSuchItem);
    EXPECT_EQ(catalog.findItem(item)->price, original);
    EXPECT_EQ(catalog.originalPrice(item), std::nullopt);
    EXPECT_FALSE(catalog.isEdited(1));
    EXPECT_FALSE(menu::editMessage(EditResult::BadSalePrice).empty());

    // 特價中：特價不能等於或高過記住的原價
    ASSERT_EQ(catalog.setSalePrice(item, original - 10), EditResult::Ok);
    EXPECT_EQ(catalog.setSalePrice(item, original), EditResult::BadSalePrice);
    EXPECT_EQ(catalog.findItem(item)->price, original - 10);
}

TEST_F(MenuFileTest, SetPriceAndRemoveCancelSale) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    const int first = catalog.findStore(1)->items[0].id;
    const int second = catalog.findStore(1)->items[1].id;
    ASSERT_EQ(catalog.setSalePrice(first, 1), menu::EditResult::Ok);
    ASSERT_EQ(catalog.setSalePrice(second, 1), menu::EditResult::Ok);

    // 特價中改價格：取消特價，新價格就是原價
    EXPECT_EQ(catalog.setPrice(first, 200), menu::EditResult::Ok);
    EXPECT_EQ(catalog.findItem(first)->price, 200);
    EXPECT_EQ(catalog.originalPrice(first), std::nullopt);

    // 刪掉特價中的餐點：特價紀錄一起刪掉，存檔不會留下 D 行
    EXPECT_EQ(catalog.removeItem(second), menu::EditResult::Ok);
    EXPECT_EQ(catalog.originalPrice(second), std::nullopt);
    std::ifstream file(path_);
    std::string line;
    while (std::getline(file, line)) {
        EXPECT_NE(line[0], 'D') << line;
    }
}

TEST_F(MenuFileTest, SaleSurvivesReload) {
    menu::StoreCatalog catalog;
    catalog.load(path_);
    const int item = catalog.findStore(1)->items[0].id;
    const int original = catalog.findItem(item)->price;
    ASSERT_EQ(catalog.setSalePrice(item, original - 5), menu::EditResult::Ok);

    menu::StoreCatalog reloaded;
    EXPECT_EQ(reloaded.load(path_), 0);
    EXPECT_EQ(reloaded.findItem(item)->price, original - 5);
    EXPECT_EQ(reloaded.originalPrice(item), original);
    EXPECT_TRUE(reloaded.isEdited(1));
}

TEST_F(MenuFileTest, BrokenSaleLinesAreSkipped) {
    writeFile(headerLine(50) +
              "D|701|200\n"           // 餐點還沒出現
              "S|7|測試小館|便當|公館\n"
              "I|7|701|雞腿飯|100|-1\n"
              "I|7|702|滷肉飯|50|-1\n"
              "I|7|703|排骨飯|90|-1\n"
              "D|701|120\n"           // 正確：雞腿飯特價 100，原價 120
              "D|702|50\n"            // 原價沒有比現價高
              "D|703|100001\n"        // 原價超過上限
              "D|999|200\n"           // 餐點不存在
              "D|702\n"               // 欄位數不對
              "D|702|abc\n");         // 原價不是數字
    menu::StoreCatalog catalog;
    EXPECT_EQ(catalog.load(path_), 6);
    EXPECT_EQ(catalog.originalPrice(701), 120);
    EXPECT_EQ(catalog.originalPrice(702), std::nullopt);
    EXPECT_EQ(catalog.originalPrice(703), std::nullopt);
}

TEST_F(MenuFileTest, SyncDropsSaleOfStoreResetToDefaults) {
    // 沒在後台改過（沒有 E 行）的預設店家被同步成最新預設資料時，舊的特價紀錄要一起清掉，
    // 不然前台會顯示錯的原價；後台改過的店照常保留特價
    auto stores = firstDefaults(50);
    stores[0].items[0].price = 10;
    stores[1].items[0].price = 10;
    const int first = stores[0].items[0].id;
    const int second = stores[1].items[0].id;
    std::string text = serialize(stores, 50, "0000000000000000");
    text += "D|" + std::to_string(first) + "|999\nE|1\nD|" + std::to_string(second) + "|999\n";
    writeFile(text);
    menu::StoreCatalog catalog;
    catalog.load(path_);
    EXPECT_EQ(catalog.originalPrice(first), 999);
    EXPECT_EQ(catalog.findItem(first)->price, 10);
    EXPECT_EQ(catalog.originalPrice(second), std::nullopt);
    EXPECT_EQ(catalog.findItem(second)->price, menu::defaultStores()[1].items[0].price);
}

TEST_F(MenuFileTest, MenuEditSetsSalePriceForStorefront) {
    writeFile(headerLine(50) + "S|7|測試小館|便當|公館\nI|7|701|雞腿飯|110|-1\n");
    BackendAccessReset reset;
    menu::registerMenuFeature(path_);
    store_account::registerStoreAccountFeature(dir_ / "data" / "store_accounts.txt");

    // 登入 → 1 雞腿飯 → 5 設定特價 80 → 再設一次，先輸入超過上限的 200 被要求重輸，再輸入 70 → 返回
    std::istringstream input("1\nstore7\n" + store_account::defaultPassword(7) + "\n1\n5\n80\n5\n200\n70\n0\n0\n0\n");
    std::ostringstream output;
    StandardStreamRedirect redirect(input, output);
    ui::Io io{std::cin, std::cout};
    ui::openFeature(io, ui::Feature::MenuEdit);

    EXPECT_EQ(menu::catalog().findItem(701)->price, 70);
    EXPECT_EQ(menu::catalog().originalPrice(701), 110);
    EXPECT_NE(output.str().find("特價已設定"), std::string::npos);
    EXPECT_NE(output.str().find("取消特價"), std::string::npos);  // 特價中才出現的選項
    ui::Hotkeys keys;
    const ui::Block storefront = menu::renderMenu(*menu::catalog().findStore(7), keys);
    EXPECT_TRUE(contains(storefront, "$70"));
    EXPECT_TRUE(contains(storefront, "原價$110"));
}

TEST(LowStockTest, ListsZeroToFiveInMenuOrderUpToThree) {
    ui::setLang(ui::Lang::Zh);
    common::Store store;
    store.items = {
        {1, "白飯", 10, -1},   // 不限量不算
        {2, "滷蛋", 15, 3},
        {3, "雞腿", 60, 6},    // 超過門檻
        {4, "排骨", 55, 0},
        {5, "豆干", 10, 5},
        {6, "海帶", 10, 1},
        {7, "貢丸", 10, 2},
    };
    EXPECT_EQ(menu::lowStockLabels(store),
              (std::vector<std::string>{"滷蛋 剩 3", "排骨 售完", "豆干 剩 5", "…等 2 項"}));

    store.items = {{1, "白飯", 10, -1}, {2, "雞腿", 60, 20}};
    EXPECT_TRUE(menu::lowStockLabels(store).empty());

    ui::setLang(ui::Lang::En);
    store.items = {{2, "Egg", 15, 3}, {4, "Pork", 55, 0}};
    EXPECT_EQ(menu::lowStockLabels(store), (std::vector<std::string>{"Egg 3 left", "Pork sold out"}));
    ui::setLang(ui::Lang::Zh);
}

namespace {

// 資料夾裡有沒有留下沒解開的鎖（safe_file 的鎖是「檔名.lock」資料夾）
bool hasLeftoverLock(const std::filesystem::path& dir) {
    for (const auto& entry : std::filesystem::recursive_directory_iterator(dir)) {
        if (entry.path().string().find(".lock") != std::string::npos) {
            return true;
        }
    }
    return false;
}

}  // namespace

// 店家改菜單到一半（輸入完價格、還沒輸入庫存）輸入 ~：回到後台首頁，新品沒有存、沒有殘留的鎖
TEST_F(MenuFileTest, TildeWhileAddingItemReturnsHomeWithoutSaving) {
    writeFile(headerLine(50) + "S|7|測試小館|便當|公館\nI|7|701|雞腿飯|110|-1\n");
    BackendAccessReset reset;
    menu::registerMenuFeature(path_);
    store_account::registerStoreAccountFeature(dir_ / "data" / "store_accounts.txt");
    const std::string before = [this] {
        std::ifstream file(path_);
        return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    }();

    int homeRenders = 0;
    std::istringstream input("1\n2\n1\nowner\nPass123!\nPass123!\n2\n120\n~\n0\n");
    std::ostringstream output;
    StandardStreamRedirect redirect(input, output);
    ui::Io io{std::cin, std::cout};
    ui::runHome(io, [&homeRenders](ui::Hotkeys& keys) {
        ++homeRenders;
        keys.add([](ui::Io& inner) { ui::openFeature(inner, ui::Feature::MenuEdit); });
        return ui::Block{"後台首頁"};
    }, {"後台首頁", "Dashboard"});

    EXPECT_EQ(homeRenders, 2);  // 進來一次、~ 回來一次，最後 0 離開
    EXPECT_EQ(menu::catalog().findItem(702), nullptr);
    const std::string after = [this] {
        std::ifstream file(path_);
        return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    }();
    EXPECT_EQ(after, before);
    EXPECT_FALSE(hasLeftoverLock(dir_));
}

namespace {

std::string ratingPlain(const std::string& text) { return std::regex_replace(text, std::regex("\x1b\\[[0-9;]*m"), ""); }

std::string ratingHomeText() {
    ui::Hotkeys keys;
    std::string text;
    for (const auto& line : ui::renderFrontend(keys)) {
        text += ratingPlain(line) + "\n";
    }
    return text;
}

// 「為你推薦」第一張卡（便當類第一家店）的評分那一段：「⭐ 4.5 (2)」或「尚無評論」
std::string firstCardRating(const std::string& home) {
    const std::size_t title = home.find("為你推薦");
    const std::size_t end = title == std::string::npos ? std::string::npos : home.find("🛵", title);
    if (end == std::string::npos) {
        return "";
    }
    const std::size_t line = home.rfind('\n', end) + 1;  // 第一個「🛵」那一行的開頭（第一張卡在最左邊）
    std::string text = home.substr(line, end - line);
    text = text.substr(text.find("│") + std::string("│").size());
    text = text.substr(text.find_first_not_of(' '));
    return text.substr(0, text.find_last_not_of(' ') + 1);
}

// 店家評論頁（前台「評論」→ 看店家評論 → 便當）上這家店的評分摘要
std::string reviewPageSummary(const std::string& storeName) {
    const bool loggedIn = account::currentUser() != nullptr;
    if (!loggedIn) {
        account::setCurrentUser({"B12902059", "看評論的人", "資工系"});  // 評論頁要先登入
    }
    struct Restore {
        bool loggedIn;
        ~Restore() {
            if (!loggedIn) {
                account::logout();
            }
        }
    } restore{loggedIn};
    std::istringstream firstIn("0\n");
    std::ostringstream firstOut;
    ui::Io firstIo{firstIn, firstOut};
    ui::openFeature(firstIo, ui::Feature::Reviews);
    std::smatch number;
    const std::string first = ratingPlain(firstOut.str());
    if (!std::regex_search(first, number, std::regex("(\\d+) 🔍 看店家評論"))) {
        return "";
    }
    std::istringstream in(number[1].str() + "\n1\n\n0\n");  // 看店家評論 → 1 便當 → Enter 返回 → 0 離開
    std::ostringstream out;
    ui::Io io{in, out};
    ui::openFeature(io, ui::Feature::Reviews);
    const std::string text = ratingPlain(out.str());
    const std::size_t at = text.rfind(storeName);
    if (at == std::string::npos) {
        return "";
    }
    // 每一列用游標定位碼隔開，所以切到下一個控制碼或換行為止
    std::string rest = text.substr(at + storeName.size());
    rest = rest.substr(0, rest.find_first_of("\x1b\n"));
    rest = rest.substr(rest.find_first_not_of(' '));
    return rest.substr(0, rest.find_last_not_of(" │") + 1);
}

review::Review draftReview(const std::string& studentId, int storeOrderId, int storeId, int stars) {
    return {0, studentId, "測試同學", storeOrderId, storeId, *schedule::parseTime("2026-12-15 12:00"), stars, "好吃", ""};
}

struct RatingFixture {
    std::filesystem::path dir;
    explicit RatingFixture(const std::string& name) : dir(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        ui::setLang(ui::Lang::Zh);
        ui::setAnimationsEnabled(false);
        menu::registerMenuFeature(dir / "stores.txt");
    }
    ~RatingFixture() {
        account::logout();
        ui::setAnimationsEnabled(true);
        review::reviews() = review::ReviewStore{};
        std::filesystem::remove_all(dir);
    }
    const common::Store& firstStore() const { return *menu::catalog().storesIn("便當").front(); }
};

}  // namespace

// 「為你推薦」的評分和評論數跟店家評論頁一樣；沒有評論、評論檔不存在都顯示「尚無評論」；跟哪個顧客登入無關
TEST(HomeRatingTest, RatingMatchesReviewPage) {
    RatingFixture fixture("foodpanda_home_rating");
    review::registerReviewFeature(fixture.dir / "reviews.txt");  // 檔案不存在：自動建立空檔
    const common::Store& store = fixture.firstStore();
    EXPECT_EQ(firstCardRating(ratingHomeText()), "尚無評論");
    EXPECT_EQ(reviewPageSummary(store.name), "尚無評論");

    ASSERT_GT(review::reviews().add(draftReview("B12902051", 9001, store.id, 5)), 0);
    ASSERT_GT(review::reviews().add(draftReview("B12902052", 9002, store.id, 4)), 0);
    ASSERT_GT(review::reviews().add(draftReview("B12902052", 9003, store.id + 1, 1)), 0);  // 別家店的不算進來
    EXPECT_EQ(firstCardRating(ratingHomeText()), "⭐ 4.5 (2)");
    EXPECT_EQ(reviewPageSummary(store.name), "4.5 ★ · 2 則評論");

    // 評分是店家的，換哪個顧客登入都一樣
    account::setCurrentUser({"B12902051", "顧客甲", "資工系"});
    EXPECT_EQ(firstCardRating(ratingHomeText()), "⭐ 4.5 (2)");
    account::setCurrentUser({"B12902053", "顧客丙", "資工系"});
    EXPECT_EQ(firstCardRating(ratingHomeText()), "⭐ 4.5 (2)");
}

// 評論檔是空的、有壞行：壞行略過，不會當掉，首頁跟評論頁一樣只算好的那幾行
TEST(HomeRatingTest, EmptyOrBrokenReviewFile) {
    RatingFixture fixture("foodpanda_home_rating_broken");
    const std::filesystem::path path = fixture.dir / "reviews.txt";
    ASSERT_TRUE(common::writeFileAtomically(path, ""));
    review::registerReviewFeature(path);
    EXPECT_EQ(firstCardRating(ratingHomeText()), "尚無評論");

    const common::Store& store = fixture.firstStore();
    ASSERT_TRUE(common::writeFileAtomically(
        path, "壞掉的一行\nR|1|B12902054|測試同學|9101|" + std::to_string(store.id) +
                  "|2026-12-15 12:00|3|普通|\nR|2|B12902055|測試同學|9102|" + std::to_string(store.id) +
                  "|2026-12-15 12:00|9|星等超過範圍|\nR|x|y\n"));
    review::registerReviewFeature(path);
    EXPECT_EQ(firstCardRating(ratingHomeText()), "⭐ 3.0 (1)");
    EXPECT_EQ(reviewPageSummary(store.name), "3.0 ★ · 1 則評論");
}

// 另一個視窗寫了評論，首頁直接按 Enter 就看到新的評分
TEST(HomeRatingTest, BlankEnterShowsReviewFromOtherWindow) {
    RatingFixture fixture("foodpanda_home_rating_refresh");
    const std::filesystem::path path = fixture.dir / "reviews.txt";
    review::registerReviewFeature(path);
    const common::Store& store = fixture.firstStore();
    ASSERT_GT(review::reviews().add(draftReview("B12902056", 9201, store.id, 2)), 0);
    std::istringstream in("\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::vector<std::string> frames;
    ui::runHome(io, [&](ui::Hotkeys& keys) {
        ui::Block screen = ui::renderFrontend(keys);
        std::string text;
        for (const auto& line : screen) {
            text += ratingPlain(line) + "\n";
        }
        frames.push_back(firstCardRating(text));
        if (frames.size() == 1) {
            review::ReviewStore otherWindow;
            otherWindow.load(path);
            EXPECT_GT(otherWindow.add(draftReview("B12902057", 9202, store.id, 5)), 0);
        }
        return screen;
    }, {"首頁", "Home"});
    ASSERT_EQ(frames.size(), 2u);
    EXPECT_EQ(frames[0], "⭐ 2.0 (1)");
    EXPECT_EQ(frames[1], "⭐ 3.5 (2)");
}

// 推薦卡的外送費跟結帳頁的運費一樣（依商圈固定收）：三張卡各用一位顧客，把那家店的餐點放進購物車再打開結帳頁比對
TEST(HomeFeeTest, CardFeeMatchesCheckoutPage) {
    RatingFixture fixture("foodpanda_home_fee");  // 店家檔不存在：自動建立預設店家
    payment::registerPaymentFeature(fixture.dir / "payment_cards.txt");
    customer_orders::registerCustomerOrdersFeature(fixture.dir / "customer_orders.txt");
    cart::registerCartFeatures(fixture.dir / "cart_data.txt", fixture.dir / "group_orders.txt",
                               fixture.dir / "abandoned_meals.txt");
    const std::string home = ratingHomeText();
    std::vector<int> fees;
    const std::regex feePattern("外送 \\$(\\d+) · (就在附近|\\d+ m)");
    for (auto it = std::sregex_iterator(home.begin(), home.end(), feePattern); it != std::sregex_iterator(); ++it) {
        fees.push_back(std::stoi((*it)[1].str()));
    }
    const std::vector<std::string> categories = {"便當", "麵食", "飲料"};
    ASSERT_EQ(fees.size(), categories.size()) << home;
    for (std::size_t i = 0; i < categories.size(); ++i) {
        const common::Store& store = *menu::catalog().storesIn(categories[i]).front();
        account::setCurrentUser({"B1290207" + std::to_string(i), "顧客", "資工系"});
        std::istringstream addIn("0\n");
        std::ostringstream addOut;
        ui::Io addIo{addIn, addOut};
        ui::openFeature(addIo, ui::Feature::Cart, store.name + "｜" + store.items.front().name);
        std::istringstream in("0\n");
        std::ostringstream out;
        ui::Io io{in, out};
        ui::openFeature(io, ui::Feature::Discount);  // 結帳頁
        std::smatch match;
        const std::string checkout = ratingPlain(out.str());
        ASSERT_TRUE(std::regex_search(checkout, match, std::regex("運費 \\$(\\d+)"))) << store.name;
        EXPECT_EQ(fees[i], std::stoi(match[1].str())) << store.name << "（" << store.area << "）";
    }
}
