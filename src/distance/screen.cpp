#include "distance/screen.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "account/account.h"
#include "cart/screen.h"
#include "customer_orders/customer_orders.h"
#include "distance/distance.h"
#include "menu/screen.h"
#include "schedule/schedule.h"
#include "ui/app.h"
#include "ui/features.h"

namespace distance {

namespace {

// 運費以結帳實際收的為準（cart 依商圈收），距離頁、首頁、結帳三邊才會一樣
int checkoutFee(const common::Store& shop) {
    cart::CartLine line;
    line.storeId = shop.id;
    const std::vector<cart::DeliveryCharge> charges = cart::checkoutDeliveryCharges({line});
    return charges.empty() ? 0 : charges.front().amount;
}

std::string originName() {
    if (const common::User* user = account::currentUser()) {
        return loadPreference(PREFERENCE_DEFAULT_PATH, user->studentId);
    }
    return "台大總圖";
}

}  // namespace

void runDistanceScreen(ui::Io& io) {
    DistanceStore store;
    store.load();
    std::string selectedName = originName();
    const Location* origin = store.findLocation(selectedName);
    if (origin == nullptr) {
        selectedName = "台大總圖";
        origin = store.findLocation(selectedName);
    }
    std::string notice;
    int selectedStoreOrderId = 0;

    if (account::currentUser() != nullptr) {
        std::string refreshError;
        // 進入時重新讀檔，看得到店家在另一個視窗剛接的單；讀失敗時沿用手上的資料
        customer_orders::orders().refresh(refreshError);
    }

    ui::runScreen(io, [&store, &origin, &selectedName, &notice, &selectedStoreOrderId](ui::Hotkeys& keys) {
        // 每次重畫都重新找外送中的訂單（直接按 Enter 重新讀檔後，舊的指標不能再用）
        std::vector<const customer_orders::OrderRecord*> mine;
        std::vector<const customer_orders::StoreOrder*> activeStores;
        if (const common::User* user = account::currentUser()) {
            mine = customer_orders::orders().of(user->studentId);
            for (const customer_orders::OrderRecord* order : mine) {
                if (order == nullptr) {
                    continue;
                }
                for (const customer_orders::StoreOrder& storeOrder : order->stores) {
                    if (storeOrder.status == customer_orders::OrderStatus::Delivering) {
                        activeStores.push_back(&storeOrder);
                    }
                }
            }
        }
        const bool stillActive = std::any_of(activeStores.begin(), activeStores.end(), [&](const auto* storeOrder) {
            return storeOrder->id == selectedStoreOrderId;
        });
        if (!stillActive) {
            selectedStoreOrderId = activeStores.empty() ? 0 : activeStores.front()->id;
        }
        ui::Block content;
        content.push_back(ui::paint(ui::t("離線估算", "Offline estimate"), ui::color::BOLD));
        content.push_back(ui::t("起點：", "Origin: ") + selectedName);
        content.push_back(ui::paint(ui::t("示範座標，結果不代表即時路況",
                                          "Demo coordinates; no live traffic"), ui::color::GRAY));
        content.push_back("");

        for (const Location& location : store.locations()) {
            const std::string locationName = location.name;
            content.push_back(keys.add([&store, &origin, &selectedName, locationName](ui::Io&) {
                selectedName = locationName;
                origin = store.findLocation(locationName);
                if (const common::User* user = account::currentUser()) {
                    savePreference(PREFERENCE_DEFAULT_PATH, user->studentId, locationName);
                }
            }) + " " + locationName);
        }
        content.push_back(keys.add([&store, &selectedName, &origin, &notice](ui::Io& customIo) {
            const std::optional<std::string> name = ui::readLine(customIo,
                ui::t("輸入已知地點名稱：", "Enter a known location name: "));
            if (!name) {
                return;
            }
            if (const Location* match = store.findLocation(*name)) {
                selectedName = match->name;
                origin = match;
                notice.clear();
                if (const common::User* user = account::currentUser()) {
                    savePreference(PREFERENCE_DEFAULT_PATH, user->studentId, match->name);
                }
            } else {
                notice = ui::t("找不到已知地點，請使用列表中的名稱。",
                               "Unknown location. Use one of the listed names.");
            }
        }) + " " + ui::t("輸入已知地點名稱", "Enter a known location"));

        if (origin != nullptr) {
            content.push_back("");
            if (!activeStores.empty()) {
                content.push_back(ui::paint(ui::t("外送中的店家", "Stores currently delivering"),
                                            ui::color::BOLD));
                for (const customer_orders::StoreOrder* storeOrder : activeStores) {
                    if (storeOrder == nullptr) {
                        continue;
                    }
                    const int storeOrderId = storeOrder->id;
                    content.push_back(keys.add([&selectedStoreOrderId, storeOrderId](ui::Io&) {
                                          selectedStoreOrderId = storeOrderId;
                                      }) +
                                      " " + storeOrder->storeName +
                                      (storeOrderId == selectedStoreOrderId
                                           ? ui::t("（目前查看）", " (selected)")
                                           : ""));
                }

                for (const customer_orders::StoreOrder* storeOrder : activeStores) {
                    if (storeOrder != nullptr && storeOrder->id == selectedStoreOrderId) {
                        const common::Store* storePointer =
                            menu::catalog().findStore(storeOrder->storeId);
                        const std::string storeArea =
                            storePointer != nullptr ? storePointer->area : "";
                        const Estimate estimate =
                            store.estimate(*origin, storeArea, storeOrder->storeId);
                        const Location* destination =
                            store.findStoreLocation(storeArea, storeOrder->storeId);
                        content.push_back("");
                        if (destination != nullptr) {
                            for (const std::string& mapLine : formatMapDiagram(*origin, *destination)) {
                                content.push_back(ui::paint(mapLine, ui::color::BLUE));
                            }
                            content.push_back(ui::t("S 起點：", "S Start: ") + selectedName +
                                              ui::t("   D 店家：", "   D Store: ") + storeOrder->storeName);
                            content.push_back(ui::paint(
                                ui::t("北方朝上｜座標示意直線，非實際道路",
                                      "North is up | Coordinate sketch, not an actual road"),
                                ui::color::GRAY));
                        }
                        content.push_back("");
                        content.push_back(ui::paint(formatRoute(selectedName, storeArea,
                                                                storeOrder->storeName),
                                                    ui::color::GREEN));
                        content.push_back(ui::t("距離：約 ", "Distance: about ") +
                                          std::to_string(estimate.distanceM) +
                                          ui::t(" 公尺｜摩托車預估 ", " m ｜ Motorcycle estimate ") +
                                          std::to_string(estimate.motorcycleMinutes) +
                                          ui::t(" 分鐘（含備餐）", " min (including prep)"));

                        const std::vector<customer_orders::DeliveryEstimate> estimates =
                            customer_orders::deliveryEstimates(mine, [&store, origin](int storeId) {
                                const common::Store* currentStore = menu::catalog().findStore(storeId);
                                if (currentStore == nullptr) {
                                    return std::optional<int>{};
                                }
                                const Estimate currentEstimate =
                                    store.estimate(*origin, currentStore->area, storeId);
                                return currentEstimate.motorcycleMinutes > 0
                                           ? std::optional<int>{currentEstimate.motorcycleMinutes}
                                           : std::optional<int>{};
                            });
                        bool foundEstimate = false;
                        for (const customer_orders::DeliveryEstimate& delivery : estimates) {
                            if (delivery.storeOrderId != storeOrder->id) {
                                continue;
                            }
                            foundEstimate = true;
                            if (delivery.eta) {
                                const schedule::Minutes now = schedule::nowTaipei();
                                const int remaining = static_cast<int>(
                                    (delivery.eta->time_since_epoch() - now.time_since_epoch()) /
                                    std::chrono::minutes{1});
                                content.push_back(ui::t("預計送達：", "Estimated arrival: ") +
                                                  schedule::formatTime(*delivery.eta));
                                content.push_back(remaining > 0
                                                      ? ui::t("剩餘約 ", "About ") +
                                                            std::to_string(remaining) +
                                                            ui::t(" 分鐘", " min remaining")
                                                      : ui::t("預計已送達，請確認收餐", "Should have arrived; please confirm receipt"));
                            } else {
                                content.push_back(ui::paint(delivery.error, ui::color::RED));
                            }
                            break;
                        }
                        if (!foundEstimate) {
                            content.push_back(ui::t("目前找不到可用的送達估算。",
                                                   "No delivery estimate is currently available."));
                        }
                        break;
                    }
                }
            } else {
                content.push_back(ui::paint(ui::t("目前沒有外送中的訂單；顯示離線估算。",
                                                  "No delivery is currently in progress; showing an offline estimate."),
                                            ui::color::GRAY));
                const menu::StoreCatalog& catalog = menu::catalog();
                const common::Store* storePointer = nullptr;
                for (const common::Store* candidate : catalog.storesIn("便當")) {
                    if (candidate == nullptr) {
                        continue;
                    }
                    storePointer = candidate;
                    break;
                }
                if (storePointer == nullptr) {
                    const std::vector<common::Store>& defaults = menu::defaultStores();
                    if (!defaults.empty()) {
                        storePointer = &defaults.front();
                    }
                }
                if (storePointer != nullptr) {
                    const Estimate estimate = store.estimate(*origin, storePointer->area, storePointer->id);
                    const Location* destination =
                        store.findStoreLocation(storePointer->area, storePointer->id);
                    content.push_back(storePointer->name + "：" + std::to_string(estimate.distanceM) +
                                      " m｜步行 " + std::to_string(estimate.walkMinutes) +
                                      " 分｜自行車 " + std::to_string(estimate.bicycleMinutes) +
                                      " 分｜摩托車 " + std::to_string(estimate.motorcycleMinutes) +
                                      " 分｜運費 " + std::to_string(checkoutFee(*storePointer)) + " 元");
                    if (destination != nullptr) {
                        for (const std::string& mapLine : formatMapDiagram(*origin, *destination)) {
                            content.push_back(ui::paint(mapLine, ui::color::BLUE));
                        }
                        content.push_back(ui::t("S 起點：", "S Start: ") + selectedName +
                                          ui::t("   D 店家：", "   D Store: ") + storePointer->name);
                        content.push_back(ui::paint(
                            ui::t("北方朝上｜座標示意直線，非實際道路",
                                  "North is up | Coordinate sketch, not an actual road"),
                            ui::color::GRAY));
                    }
                    content.push_back("路線估算：" + formatRoute(selectedName, storePointer->area,
                                                                 storePointer->name));
                }
            }
        }
        if (!notice.empty()) {
            content.push_back(ui::paint(notice, ui::color::RED));
        }
        return ui::box(content, ui::screenWidth(), ui::color::LINE,
                       ui::t("📍 外送地圖／距離估算", "📍 Delivery map / Distance"));
    });
}

void registerDistanceFeature() {
    ui::registerFeature(ui::Feature::Distance, [](ui::Io& io) {
        runDistanceScreen(io);
    });
    ui::registerFeature(ui::Feature::DeliveryMap, [](ui::Io& io) {
        runDistanceScreen(io);
    });
    // 前台首頁左上「📍 位置」：跟距離設定頁的起點一樣（存的位置不在位置清單裡就用台大總圖）。
    // 每次畫首頁都用 loadPreference（safe_file 的 readFile）重讀，另一個視窗剛改的位置按 Enter 就看得到
    ui::setLocationProvider([] {
        const std::string name = originName();
        if (name == "台大總圖") {
            return name;
        }
        DistanceStore store;  // 位置清單只在第一次缺檔時建立，之後只讀
        store.load();
        return store.findLocation(name) != nullptr ? name : std::string("台大總圖");
    });
    // 首頁推薦卡的距離：跟距離設定頁同一個起點（存的位置找不到就用台大總圖）、同一個 estimate；
    // 起點或店家位置都找不到時回傳 nullopt，menu 會沿用原本的商圈估算
    menu::setHomeDistanceProvider([](const common::Store& shop) -> std::optional<menu::HomeDistance> {
        DistanceStore store;
        store.load();
        const Location* origin = store.findLocation(originName());
        if (origin == nullptr) {
            origin = store.findLocation("台大總圖");
        }
        if (origin == nullptr || store.findStoreLocation(shop.area, shop.id) == nullptr) {
            return std::nullopt;
        }
        const Estimate estimate = store.estimate(*origin, shop.area, shop.id);
        return menu::HomeDistance{estimate.distanceM, estimate.motorcycleMinutes};
    });
}

}  // namespace distance
