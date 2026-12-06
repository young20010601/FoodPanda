#include "menu/screen.h"

#include <cstddef>
#include <vector>

#include "ui/features.h"

namespace menu {

namespace {

constexpr std::size_t LIST_WIDTH = 92;      // 店家列表跟首頁一樣寬
constexpr std::size_t CATEGORY_WIDTH = 10;  // 「🍱 便當」那一欄
constexpr std::size_t STORE_CELL_WIDTH = 26;
constexpr std::size_t STORES_PER_ROW = 3;
constexpr std::size_t MENU_WIDTH = 60;
constexpr std::size_t ITEM_NAME_WIDTH = 34;
constexpr std::size_t PRICE_WIDTH = 8;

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
                row += ui::padRight(key + " " + store->name, STORE_CELL_WIDTH);
            }
            content.push_back(row);
        }
    }
    return ui::box(content, LIST_WIDTH, ui::color::LINE, "🍴 " + ui::t("所有店家", "All stores"));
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
            content.push_back("   " + ui::paint(ui::padRight(item.name, ITEM_NAME_WIDTH) + padLeft(price, PRICE_WIDTH) +
                                                 ui::t("  售完", "  Sold out"),
                                             ui::color::GRAY));
            continue;
        }
        const std::string key = keys.add(ui::opener(ui::Feature::Cart, store.name + "｜" + item.name));
        content.push_back(ui::padRight(key, 3) + ui::padRight(item.name, ITEM_NAME_WIDTH) + padLeft(price, PRICE_WIDTH));
    }
    content.push_back("");
    content.push_back(ui::paint(ui::t("輸入餐點號碼加入購物車", "Enter an item number to add it to the cart"),
                                ui::color::GRAY));
    return ui::box(content, MENU_WIDTH, ui::color::MAGENTA, icon(store.category) + " " + store.name);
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
        const int minutes = 15 + meters / 100;      // 備餐 15 分鐘，再加上每 100 公尺 1 分鐘
        const int fee = meters <= 700 ? 15 : 25;    // 700 公尺內外送費 15 元，再遠 25 元
        cards.push_back({icon(s.category), s.name, 0, 0, minutes, fee, meters, ""});
    }
    return cards;
}

void registerMenuFeature(const std::filesystem::path& path) {
    catalog().load(path);
    ui::setRecommended(homeCards(catalog()));
    ui::registerFeature(ui::Feature::Menu, [](ui::Io& io) { runMenu(io, catalog(), ui::selectedItem()); });
}

}  // namespace menu
