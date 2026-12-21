#include "menu/screen.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "common/input.h"
#include "cart/screen.h"
#include "common/safe_file.h"
#include "prep_time/prep_time.h"
#include "review/review.h"
#include "store_account/screen.h"
#include "ui/features.h"

namespace menu {

namespace {

constexpr std::size_t CATEGORY_WIDTH = 10;  // 「🍱 便當」那一欄
constexpr std::size_t STORES_PER_ROW = 3;
constexpr std::size_t PRICE_WIDTH = 8;

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }

// 店家列表一格的寬度：種類欄以外平分成 STORES_PER_ROW 格（畫面 92 格時是 26）
std::size_t storeCellWidth() { return (boxWidth() - 4 - CATEGORY_WIDTH) / STORES_PER_ROW; }

// 售完標示「  售完」，沒售完的餐點也留這一欄，價格才會對齊同一欄
std::string soldOutLabel() { return ui::t("  售完", "  Sold out"); }

// 特價時價格後面接的「  原價$N」
std::string originalPriceLabel(int original) { return ui::t("  原價$", "  was $") + std::to_string(original); }

// 價格後面那一欄（售完、原價）留的寬度：取兩者最寬的，原價留到 MAX_PRICE；沒有標示的餐點也留，價格才會對齊同一欄
std::size_t trailingWidth() {
    return std::max(ui::displayWidth(soldOutLabel()), ui::displayWidth(originalPriceLabel(MAX_PRICE)));
}

// 餐點名稱那一欄：框內扣掉號碼 3 格、價格欄、後面的標示欄，剩下的都給名稱，價格和標示靠右
std::size_t itemNameWidth() { return boxWidth() - 4 - 3 - PRICE_WIDTH - trailingWidth(); }

// 種類圖示，跟首頁分類一樣
std::string icon(const std::string& category) {
    static const std::vector<std::string> icons = {"🍱", "🍜", "🍔", "🧋", "🥗", "🍰", "🍳", "🍲"};
    const auto& list = categories();
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (list[i] == category) {
            return icons[i];
        }
    }
    return "🍴";
}

std::string padLeft(const std::string& text, std::size_t width) {
    const std::size_t w = ui::displayWidth(text);
    return w >= width ? text : std::string(width - w, ' ') + text;
}

void openMenu(ui::Io& io, int storeId) {
    // 每次重畫都用編號重新找店家：直接按 Enter 重新讀菜單後，舊的店家資料不能再用
    ui::runScreen(io, [storeId](ui::Hotkeys& keys) {
        const common::Store* store = catalog().findStore(storeId);
        if (store == nullptr) {
            return ui::box({ui::t("這家店已不存在。", "This store no longer exists.")}, boxWidth(), ui::color::LINE);
        }
        return renderMenu(*store, keys);
    });
}

std::optional<std::string> readEditName(ui::Io& io) {
    while (true) {
        const auto name = ui::readLine(io, ui::t("餐點名稱（不可空白）：", "Item name (cannot be blank): "));
        if (!name || isValidName(*name)) {
            return name;
        }
        io.out << editMessage(EditResult::BadName) << '\n';
    }
}

void runItemEditor(ui::Io& io, int storeId, int itemId) {
    std::string status;
    ui::runScreen(io, [&status, storeId, itemId](ui::Hotkeys& keys) {
        const common::Store* store = catalog().findStore(storeId);
        const common::MenuItem* item = catalog().findItem(itemId);
        ui::Block content;
        if (store == nullptr || item == nullptr) {
            content.push_back(ui::t("這道餐點已不存在。", "This item no longer exists."));
        } else {
            content.push_back(ui::t("店家：", "Store: ") + store->name);
            const std::optional<int> original = catalog().originalPrice(itemId);
            const std::string saleNote = original ? ui::t("（特價，原價 $", " (on sale, was $") +
                                                        std::to_string(*original) + ui::t("）", ")")
                                                  : "";
            content.push_back(ui::t("餐點：", "Item: ") + item->name + "  $" + std::to_string(item->price) + saleNote +
                              "  " +
                              (item->stock < 0 ? ui::t("不限量", "Unlimited")
                                               : item->stock == 0 ? ui::t("售完", "Sold out")
                                                                  : ui::t("庫存 ", "Stock ") +
                                                                        std::to_string(item->stock)));
            content.push_back("");
            const std::string renameKey = keys.add([&status, itemId](ui::Io& io) {
                while (true) {
                    const auto name = readEditName(io);
                    if (!name) {
                        return;
                    }
                    const EditResult result = catalog().renameItem(itemId, *name);
                    status = result == EditResult::Ok ? ui::t("餐點名稱已更新。", "Item name updated.")
                                                      : editMessage(result);
                    if (result != EditResult::DuplicateName) {
                        return;
                    }
                    io.out << status << '\n';
                }
            });
            content.push_back(renameKey + " " + ui::t("修改名稱", "Rename"));
            const std::string priceKey = keys.add([&status, itemId](ui::Io& io) {
                const auto price =
                    ui::readInt(io, ui::t("輸入新價格（1～100000 元）：", "Enter the new price (1-100000): "),
                                    1, MAX_PRICE);
                if (price) {
                    const bool wasOnSale = catalog().originalPrice(itemId).has_value();
                    const EditResult result = catalog().setPrice(itemId, *price);
                    status = result != EditResult::Ok ? editMessage(result)
                             : wasOnSale ? ui::t("已取消特價，價格已更新。", "Sale cancelled and price updated.")
                                         : ui::t("價格已更新。", "Price updated.");
                }
            });
            content.push_back(priceKey + " " + ui::t("修改價格", "Change price"));
            const std::string stockKey = keys.add([&status, itemId](ui::Io& io) {
                const auto stock = ui::readInt(io,
                    ui::t("輸入庫存（-1 不限量、0 售完、正數為數量）：",
                          "Enter stock (-1 unlimited, 0 sold out, positive for quantity): "),
                    -1, std::numeric_limits<int>::max());
                if (stock) {
                    const EditResult result = catalog().setStock(itemId, *stock);
                    status = result == EditResult::Ok ? ui::t("庫存已更新。", "Stock updated.") : editMessage(result);
                }
            });
            content.push_back(stockKey + " " + ui::t("修改庫存", "Change stock"));
            const std::string removeKey = keys.add([&status, itemId](ui::Io& io) {
                const auto confirmed = ui::readInt(io,
                    ui::t("永久刪除這道餐點？（1 確認，0 取消）：",
                          "Permanently delete this item? (1 confirm, 0 cancel): "),
                    0, 1);
                if (!confirmed) {
                    return;
                }
                if (*confirmed == 0) {
                    status = ui::t("已取消刪除。", "Deletion cancelled.");
                    return;
                }
                const EditResult result = catalog().removeItem(itemId);
                status = result == EditResult::Ok ? ui::t("餐點已永久刪除。", "Item permanently deleted.")
                                                  : editMessage(result);
            });
            content.push_back(removeKey + " " + ui::t("永久刪除", "Delete permanently"));
            // 特價選項排在最後，原本 1～4 號的操作編號不變
            // 特價上限是原價減 1；已經在特價時以記住的原價為準
            const int basePrice = original.value_or(item->price);
            const std::string saleKey = keys.add([&status, itemId, basePrice](ui::Io& io) {
                const auto sale = ui::readInt(io, ui::t("輸入特價（1～" + std::to_string(basePrice - 1) + " 元，0 取消）：",
                                                        "Enter the sale price (1-" + std::to_string(basePrice - 1) +
                                                            ", 0 to cancel): "),
                                                  0, basePrice - 1);
                if (!sale || *sale == 0) {
                    return;
                }
                const EditResult result = catalog().setSalePrice(itemId, *sale);
                status = result == EditResult::Ok ? ui::t("特價已設定，前台菜單馬上看得到。", "Sale price set.")
                                                  : editMessage(result);
            });
            content.push_back(saleKey + " " + ui::t("設定特價", "Set sale price"));
            if (original) {
                const std::string clearKey = keys.add([&status, itemId](ui::Io&) {
                    const EditResult result = catalog().clearSale(itemId);
                    status = result == EditResult::Ok ? ui::t("已取消特價，恢復原價。", "Sale cancelled.")
                                                      : editMessage(result);
                });
                content.push_back(clearKey + " " + ui::t("取消特價", "Cancel sale"));
            }
        }
        if (!status.empty()) {
            content.push_back("");
            content.push_back(ui::paint(status, ui::color::GRAY));
        }
        return ui::box(content, boxWidth(), ui::color::MAGENTA, ui::t("菜單與庫存", "Menu & stock"));
    });
}

void runStoreEditor(ui::Io& io, int storeId) {
    std::string status;
    ui::runScreen(io, [&status, storeId](ui::Hotkeys& keys) {
        const common::Store* store = catalog().findStore(storeId);
        ui::Block content;
        if (store == nullptr) {
            content.push_back(ui::t("找不到這家店。", "Store not found."));
            return ui::box(content, boxWidth(), ui::color::LINE, ui::t("菜單與庫存", "Menu & stock"));
        }
        content.push_back(ui::t("選擇餐點進行修改，或新增餐點。", "Select an item to edit, or add an item."));
        content.push_back("");
        for (const common::MenuItem& item : store->items) {
            const std::string key = keys.add([storeId, itemId = item.id](ui::Io& io) {
                runItemEditor(io, storeId, itemId);
            });
            const std::string stock = item.stock < 0 ? ui::t("不限量", "Unlimited")
                                                     : item.stock == 0 ? ui::t("售完", "Sold out")
                                                                       : ui::t("庫存 ", "Stock ") +
                                                                             std::to_string(item.stock);
            const std::string sale =
                catalog().originalPrice(item.id) ? ui::paint(ui::t("（特價）", " (sale)"), ui::color::YELLOW) : "";
            content.push_back(key + " " + item.name + "  $" + std::to_string(item.price) + sale + "  " + stock);
        }
        const std::string addKey = keys.add([&status, storeId](ui::Io& io) {
            const auto price =
                ui::readInt(io, ui::t("輸入價格（1～100000 元）：", "Enter the price (1-100000): "), 1, MAX_PRICE);
            if (!price) {
                return;
            }
            const auto stock = ui::readInt(io,
                ui::t("輸入庫存（-1 不限量、0 售完、正數為數量）：",
                      "Enter stock (-1 unlimited, 0 sold out, positive for quantity): "),
                -1, std::numeric_limits<int>::max());
            if (!stock) {
                return;
            }
            while (true) {
                const auto name = readEditName(io);
                if (!name) {
                    return;
                }
                const EditResult result = catalog().addItem(storeId, *name, *price, *stock);
                status = result == EditResult::Ok ? ui::t("餐點已新增。", "Item added.") : editMessage(result);
                if (result != EditResult::DuplicateName) {
                    return;
                }
                io.out << status << '\n';
            }
        });
        content.push_back("");
        content.push_back(addKey + " " + ui::t("新增餐點", "Add item"));
        if (!status.empty()) {
            content.push_back("");
            content.push_back(ui::paint(status, ui::color::GRAY));
        }
        return ui::box(content, boxWidth(), ui::color::MAGENTA, ui::t("菜單與庫存：", "Menu & stock: ") + store->name);
    });
}

void runMenuEditor(ui::Io& io) {
    const common::Store* store = store_account::currentStore();
    if (store == nullptr) {
        ui::runScreen(io, [](ui::Hotkeys&) {
            return ui::box({ui::paint(ui::t("目前沒有登入有效的店家，無法編輯菜單。",
                                            "No authenticated store is available to edit."),
                                      ui::color::RED)},
                           60, ui::color::LINE, ui::t("菜單與庫存", "Menu & stock"));
        });
        return;
    }
    runStoreEditor(io, store->id);
}

}  // namespace

StoreCatalog& catalog() {
    static StoreCatalog data;
    return data;
}

ui::Block renderStoreList(const StoreCatalog& data, ui::Hotkeys& keys, const std::string& notFound) {
    ui::Block content;
    if (!notFound.empty()) {
        content.push_back(ui::paint(ui::t("找不到「", "Can't find \"") + ui::fit(notFound, 30) +
                                        ui::t("」，請從下面選一家店。", "\". Please pick a store below."),
                                    ui::color::RED));
    }
    content.push_back(ui::paint(ui::t("台大周邊的餐廳，輸入號碼看菜單", "Restaurants near NTU. Enter a number to see the menu"),
                                ui::color::GRAY));
    if (data.stores().empty()) {
        content.push_back("");
        content.push_back(ui::t("目前沒有任何店家。", "No stores yet."));
    }
    for (const auto& category : categories()) {
        const auto stores = data.storesIn(category);
        if (stores.empty()) {
            continue;
        }
        content.push_back("");
        for (std::size_t i = 0; i < stores.size(); i += STORES_PER_ROW) {
            // 同一個種類換行時，種類名稱只在第一行顯示
            std::string row =
                ui::padRight(i == 0 ? icon(category) + " " + ui::paint(category, ui::color::BOLD) : "", CATEGORY_WIDTH);
            for (std::size_t j = i; j < stores.size() && j < i + STORES_PER_ROW; ++j) {
                const common::Store* store = stores[j];
                const std::string key = keys.add([id = store->id](ui::Io& io) { openMenu(io, id); });
                row += ui::padRight(key + " " + store->name, storeCellWidth());
            }
            content.push_back(row);
        }
    }
    return ui::box(content, boxWidth(), ui::color::LINE, "🍴 " + ui::t("所有店家", "All stores"));
}

ui::Block renderMenu(const common::Store& store, ui::Hotkeys& keys) {
    ui::Block content = {
        ui::paint("📍 " + store.area + " · " + store.category, ui::color::GRAY),
        "",
    };
    if (store.items.empty()) {
        content.push_back(ui::t("這家店還沒有上架任何餐點。", "No items on the menu yet."));
    }
    for (const auto& item : store.items) {
        const std::string price = "$" + std::to_string(item.price);
        if (item.stock == 0) {
            // 售完的餐點不給號碼，不能點
            content.push_back("   " + ui::paint(ui::padRight(item.name, itemNameWidth()) + padLeft(price, PRICE_WIDTH) +
                                                 soldOutLabel(),
                                             ui::color::GRAY));
            continue;
        }
        const std::string key = keys.add(ui::opener(ui::Feature::Cart, store.name + "｜" + item.name));
        std::string row = ui::padRight(key, 3) + ui::padRight(item.name, itemNameWidth());
        // 特價：價格用金色，後面接灰色的原價（終端機不一定支援刪除線，所以不用）
        if (const auto original = catalog().originalPrice(item.id)) {
            row += ui::paint(padLeft(price, PRICE_WIDTH), ui::color::YELLOW) +
                   ui::paint(originalPriceLabel(*original), ui::color::GRAY);
        } else {
            row += padLeft(price, PRICE_WIDTH);
        }
        content.push_back(row);
    }
    content.push_back("");
    content.push_back(ui::paint(ui::t("輸入餐點號碼加入購物車", "Enter an item number to add it to the cart"),
                                ui::color::GRAY));
    return ui::box(content, boxWidth(), ui::color::MAGENTA, icon(store.category) + " " + store.name);
}

void runMenu(ui::Io& io, const StoreCatalog& data, const std::string& storeName) {
    if (const common::Store* store = data.findStore(storeName)) {
        openMenu(io, store->id);
        return;
    }
    // 複製店名：按餐點時 ui::selectedItem() 會變成「店名｜餐點」，不能一直參考它
    const std::string notFound = storeName;
    ui::runScreen(io, [&data, notFound](ui::Hotkeys& keys) { return renderStoreList(data, keys, notFound); });
}

namespace {

// 一家店的首頁卡片（商圈估算，還沒套 distance 的估算）：homeCards 和 storeCard 共用
ui::StoreCard areaCard(const common::Store& s) {
    // 各商圈到台大總圖的大約距離（公尺），用來估算送達時間和外送費；不在表上的商圈算 1000 公尺
    struct AreaDistance {
        std::string area;
        int meters;
    };
    static const std::vector<AreaDistance> distances = {{"溫州街", 600}, {"公館", 700}, {"118巷", 900}};
    int meters = 1000;
    for (const auto& d : distances) {
        if (d.area == s.area) {
            meters = d.meters;
        }
    }
    // 備餐時間用店家在後台設定的值（沒設定 15 分鐘），再加上每 100 公尺 1 分鐘
    const int minutes = prep_time::minutesOf(s.id).value_or(prep_time::DEFAULT_MINUTES) + meters / 100;
    // 外送費用結帳頁同一個函式（依商圈固定收）；目錄裡找不到這家店時沿用原本的估算
    cart::CartLine line;
    line.storeId = s.id;
    const std::vector<cart::DeliveryCharge> charges = cart::checkoutDeliveryCharges({line});
    const int fee = charges.empty() ? (meters <= 700 ? 15 : 25) : charges.front().amount;
    // 評分、評論數跟店家評論頁同一個來源（review 的 summary）；沒有評論時 count 是 0，首頁顯示「尚無評論」
    const review::Summary rating = review::reviews().summary(s.id);
    return {icon(s.category), s.name, rating.average10, rating.count, minutes, fee, meters, ""};
}

}  // namespace

std::vector<ui::StoreCard> homeCards(const StoreCatalog& data) {
    std::vector<ui::StoreCard> cards;
    for (const std::string category : {"便當", "麵食", "飲料"}) {
        const auto stores = data.storesIn(category);
        if (!stores.empty()) {
            cards.push_back(areaCard(*stores.front()));
        }
    }
    return cards;
}

std::function<std::optional<HomeDistance>(const common::Store&)>& homeDistanceProvider() {
    static std::function<std::optional<HomeDistance>(const common::Store&)> provider;
    return provider;
}

namespace {

// 有 distance 的估算就換掉商圈估算的距離和送達時間；算不出來（nullopt）保留商圈估算，0 m 是店就在起點那一區
void applyHomeDistance(ui::StoreCard& card, const common::Store& store) {
    if (!homeDistanceProvider()) {
        return;
    }
    const std::optional<HomeDistance> estimate = homeDistanceProvider()(store);
    if (estimate && estimate->meters >= 0 && estimate->minutes > 0) {
        card.distanceM = estimate->meters;
        card.minutes = estimate->minutes;
    }
}

}  // namespace

ui::StoreCard storeCard(const common::Store& store) {
    ui::StoreCard card = areaCard(store);
    applyHomeDistance(card, store);
    return card;
}

void setHomeDistanceProvider(std::function<std::optional<HomeDistance>(const common::Store&)> provider) {
    homeDistanceProvider() = std::move(provider);
}

void registerMenuFeature(const std::filesystem::path& path) {
    {
        const auto lock = common::FileLock::acquire(path);  // 另一個視窗正在存檔時，等它存完再讀
        catalog().load(path);
    }
    // 推薦店家卡每次畫首頁時重算：所有 refresher（菜單、評論）都重讀完才呼叫，評分看得到另一個視窗剛寫的評論
    ui::setRecommendedProvider([] {
        std::vector<ui::StoreCard> cards = homeCards(catalog());
        for (ui::StoreCard& card : cards) {
            if (const common::Store* store = catalog().findStore(card.name)) {
                applyHomeDistance(card, *store);
            }
        }
        return cards;
    });
    // 畫首頁前、直接按 Enter 重新整理時重新讀菜單（後台視窗剛改的價格、庫存）。
    // 菜單畫面每次重畫都用編號重新找店家；換下來的舊資料留到回首頁才釋放（common::retire）
    ui::addDataRefresher([] { catalog().refresh(); });
    ui::registerFeature(ui::Feature::Menu, [](ui::Io& io) { runMenu(io, catalog(), ui::selectedItem()); });
    ui::registerFeature(ui::Feature::MenuEdit, [](ui::Io& io) { runMenuEditor(io); });
    // 後台「庫存不足」那一行：只看目前登入的店家，每次畫後台時重新算
    ui::setLowStockProvider([]() {
        const std::optional<int> storeId = store_account::currentStoreId();
        const common::Store* store = storeId ? catalog().findStore(*storeId) : nullptr;
        return store == nullptr ? std::vector<std::string>{} : lowStockLabels(*store);
    });
}

}  // namespace menu
