#include "prep_time/screen.h"

#include <algorithm>
#include <chrono>
#include <string>

#include "account/account.h"
#include "common/input.h"
#include "distance/distance.h"
#include "menu/screen.h"
#include "prep_time/prep_time.h"
#include "schedule/schedule.h"
#include "store_account/screen.h"
#include "ui/features.h"

namespace prep_time {

namespace {

// 讓店家輸入新的備餐時間；輸入錯誤要求重輸，0 或 EOF 取消。回傳要顯示在畫面上的訊息
std::string askMinutes(ui::Io& io, int storeId) {
    const std::string prompt = ui::t("輸入平均備餐時間 ", "Average prep time ") + std::to_string(MIN_MINUTES) + "～" +
                               std::to_string(MAX_MINUTES) + ui::t(" 分鐘（0 取消）> ", " min (0 cancel) > ");
    while (true) {
        const std::optional<std::string> line = ui::readLine(io, prompt);
        if (!line) {
            return "";
        }
        const std::optional<int> minutes = common::parseInt(*line);
        if (minutes && *minutes == 0) {
            return "";
        }
        if (minutes && *minutes >= MIN_MINUTES && *minutes <= MAX_MINUTES) {
            std::string error;
            if (!setMinutes(storeId, *minutes, error)) {
                return error;
            }
            return ui::t("已更新為 ", "Updated to ") + std::to_string(*minutes) + ui::t(" 分鐘", " min");
        }
        io.out << ui::paint(ui::t("請輸入 0～", "Enter 0-") + std::to_string(MAX_MINUTES) + ui::t(" 的整數。", "."),
                            ui::color::RED)
               << '\n';
    }
}

// 顧客到某家店的「備餐＋摩托車外送」分鐘；distance 的 estimate 已經把備餐時間算進去
int minutesForStore(const distance::DistanceStore& places, const distance::Location& origin, int storeId) {
    const common::Store* store = menu::catalog().findStore(storeId);
    return places.estimate(origin, store != nullptr ? store->area : "", storeId).motorcycleMinutes;
}

}  // namespace

void runPrepTimeScreen(ui::Io& io, std::optional<int> storeId) {
    std::string notice;
    ui::runScreen(io, [&notice, storeId](ui::Hotkeys& keys) {
        ui::Block content;
        if (!storeId) {
            content.push_back(ui::paint(ui::t("請先登入店家帳號。", "Please log in as a store first."), ui::color::RED));
            return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("⏰ 備餐時間", "⏰ Prep time"));
        }
        const std::optional<int> minutes = minutesOf(*storeId);
        content.push_back(ui::t("目前平均備餐時間：", "Average prep time: ") +
                          (minutes ? std::to_string(*minutes) + ui::t(" 分鐘", " min")
                                   : ui::t("未設定（預設 ", "not set (default ") + std::to_string(DEFAULT_MINUTES) +
                                         ui::t(" 分鐘）", " min)")));
        content.push_back(ui::paint(ui::t("顧客看到的送達時間 = 備餐時間 + 外送時間",
                                          "Customer ETA = prep time + delivery time"),
                                    ui::color::GRAY));
        content.push_back("");
        const int id = *storeId;
        content.push_back(keys.add([&notice, id](ui::Io& actionIo) { notice = askMinutes(actionIo, id); }) + " " +
                          ui::t("修改備餐時間", "Change prep time"));
        if (!notice.empty()) {
            content.push_back(ui::paint(notice, ui::color::GREEN));
        }
        return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("⏰ 備餐時間", "⏰ Prep time"));
    });
}

std::optional<ui::DeliveryStatus> arrivalOf(const std::vector<const customer_orders::OrderRecord*>& orders,
                                            const std::function<int(int)>& minutesForStore) {
    const customer_orders::OrderRecord* latest = nullptr;
    for (const customer_orders::OrderRecord* order : orders) {
        if (order == nullptr || (latest != nullptr && order->id <= latest->id)) {
            continue;
        }
        const bool active = std::any_of(order->stores.begin(), order->stores.end(), [](const auto& store) {
            return store.status == customer_orders::OrderStatus::Paid;
        });
        if (active && schedule::parseTime(order->orderedAt)) {
            latest = order;
        }
    }
    if (latest == nullptr) {
        return std::nullopt;
    }
    int longest = 0;
    for (const customer_orders::StoreOrder& store : latest->stores) {
        if (store.status == customer_orders::OrderStatus::Paid) {
            longest = std::max(longest, minutesForStore(store.storeId));
        }
    }
    // orderedAt 是台灣時間（UTC+8），換成 system_clock 要減 8 小時
    const schedule::Minutes orderedAt = *schedule::parseTime(latest->orderedAt);
    const std::chrono::sys_time<std::chrono::minutes> arrival{orderedAt.time_since_epoch() - std::chrono::hours{8} +
                                                              std::chrono::minutes{longest}};
    return ui::DeliveryStatus{latest->id, arrival};
}

void registerPrepTimeFeature() {
    ui::registerFeature(ui::Feature::PrepTime,
                        [](ui::Io& io) { runPrepTimeScreen(io, store_account::currentStoreId()); });

    ui::setDeliveryProvider([]() -> std::optional<ui::DeliveryStatus> {
        const common::User* user = account::currentUser();
        if (user == nullptr) {
            return std::nullopt;
        }
        const std::vector<const customer_orders::OrderRecord*> mine = customer_orders::orders().of(user->studentId);
        if (mine.empty()) {
            return std::nullopt;
        }
        distance::DistanceStore places;
        places.load();
        const distance::Location* origin =
            places.findLocation(distance::loadPreference(distance::PREFERENCE_DEFAULT_PATH, user->studentId));
        if (origin == nullptr) {
            origin = places.findLocation("台大總圖");
        }
        if (origin == nullptr) {
            return std::nullopt;
        }
        return arrivalOf(mine, [&places, origin](int storeId) { return minutesForStore(places, *origin, storeId); });
    });
}

}  // namespace prep_time
