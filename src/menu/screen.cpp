#include "menu/screen.h"

#include <cstddef>
#include <limits>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

#include "common/input.h"
#include "prep_time/prep_time.h"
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

// 餐點名稱那一欄：框內扣掉號碼 3 格、價格欄、售完欄，剩下的都給名稱，價格和售完標示靠右
std::size_t itemNameWidth() { return boxWidth() - 4 - 3 - PRICE_WIDTH - ui::displayWidth(soldOutLabel()); }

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

void openMenu(ui::Io& io, const common::Store& store) {
    ui::runScreen(io, [&store](ui::Hotkeys& keys) { return renderMenu(store, keys); });
}

std::optional<std::string> readEditName(ui::Io& io) {
    while (true) {
        io.out << ui::t("餐點名稱（不可空白）：", "Item name (cannot be blank): ");
        const auto name = common::readLine(io.in);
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
            content.push_back(ui::t("餐點：", "Item: ") + item->name + "  $" + std::to_string(item->price) + "  " +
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
            const std::string priceKey = keys.add([&status, itemId](ui::Io&) {
                const auto price =
                    common::readInt(ui::t("輸入新價格（1～100000 元）：", "Enter the new price (1-100000): "),
                                    1, MAX_PRICE);
                if (price) {
                    const EditResult result = catalog().setPrice(itemId, *price);
                    status = result == EditResult::Ok ? ui::t("價格已更新。", "Price updated.") : editMessage(result);
                }
            });
            content.push_back(priceKey + " " + ui::t("修改價格", "Change price"));
            const std::string stockKey = keys.add([&status, itemId](ui::Io&) {
                const auto stock = common::readInt(
                    ui::t("輸入庫存（-1 不限量、0 售完、正數為數量）：",
                          "Enter stock (-1 unlimited, 0 sold out, positive for quantity): "),
                    -1, std::numeric_limits<int>::max());
                if (stock) {
                    const EditResult result = catalog().setStock(itemId, *stock);
                    status = result == EditResult::Ok ? ui::t("庫存已更新。", "Stock updated.") : editMessage(result);
                }
            });
            content.push_back(stockKey + " " + ui::t("修改庫存", "Change stock"));
            const std::string removeKey = keys.add([&status, itemId](ui::Io&) {
                const auto confirmed = common::readInt(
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
            content.push_back(key + " " + item.name + "  $" + std::to_string(item.price) + "  " + stock);
        }
        const std::string addKey = keys.add([&status, storeId](ui::Io& io) {
            const auto price =
                common::readInt(ui::t("輸入價格（1～100000 元）：", "Enter the price (1-100000): "), 1, MAX_PRICE);
            if (!price) {
                return;
            }
            const auto stock = common::readInt(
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
                const std::string key = keys.add([store](ui::Io& io) { openMenu(io, *store); });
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
        content.push_back(ui::padRight(key, 3) + ui::padRight(item.name, itemNameWidth()) + padLeft(price, PRICE_WIDTH));
    }
    content.push_back("");
    content.push_back(ui::paint(ui::t("輸入餐點號碼加入購物車", "Enter an item number to add it to the cart"),
                                ui::color::GRAY));
    return ui::box(content, boxWidth(), ui::color::MAGENTA, icon(store.category) + " " + store.name);
}

void runMenu(ui::Io& io, const StoreCatalog& data, const std::string& storeName) {
    if (const common::Store* store = data.findStore(storeName)) {
        openMenu(io, *store);
        return;
    }
    // 複製店名：按餐點時 ui::selectedItem() 會變成「店名｜餐點」，不能一直參考它
    const std::string notFound = storeName;
    ui::runScreen(io, [&data, notFound](ui::Hotkeys& keys) { return renderStoreList(data, keys, notFound); });
}

std::vector<ui::StoreCard> homeCards(const StoreCatalog& data) {
    // 各商圈到台大總圖的大約距離（公尺），用來估算送達時間和外送費；不在表上的商圈算 1000 公尺
    struct AreaDistance {
        std::string area;
        int meters;
    };
    static const std::vector<AreaDistance> distances = {{"溫州街", 600}, {"公館", 700}, {"118巷", 900}};
    std::vector<ui::StoreCard> cards;
    for (const std::string category : {"便當", "麵食", "飲料"}) {
        const auto stores = data.storesIn(category);
        if (stores.empty()) {
            continue;
        }
        const common::Store& s = *stores.front();
        int meters = 1000;
        for (const auto& d : distances) {
            if (d.area == s.area) {
                meters = d.meters;
            }
        }
        // 備餐時間用店家在後台設定的值（沒設定 15 分鐘），再加上每 100 公尺 1 分鐘
        const int minutes = prep_time::minutesOf(s.id).value_or(prep_time::DEFAULT_MINUTES) + meters / 100;
        const int fee = meters <= 700 ? 15 : 25;    // 700 公尺內外送費 15 元，再遠 25 元
        cards.push_back({icon(s.category), s.name, 0, 0, minutes, fee, meters, ""});
    }
    return cards;
}

void registerMenuFeature(const std::filesystem::path& path) {
    catalog().load(path);
    ui::setRecommended(homeCards(catalog()));
    ui::registerFeature(ui::Feature::Menu, [](ui::Io& io) { runMenu(io, catalog(), ui::selectedItem()); });
    ui::registerFeature(ui::Feature::MenuEdit, [](ui::Io& io) { runMenuEditor(io); });
}

}  // namespace menu
