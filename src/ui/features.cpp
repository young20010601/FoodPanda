#include "ui/features.h"

#include <map>
#include <ostream>
#include <utility>

namespace ui {

namespace {

std::string currentItem;

std::map<Feature, Handler>& registry() {
    static std::map<Feature, Handler> handlers;
    return handlers;
}

BackendAuthenticator& backendAuthenticator() {
    static BackendAuthenticator handler;
    return handler;
}

BackendLogoutHandler& backendLogoutHandler() {
    static BackendLogoutHandler handler;
    return handler;
}

FrontendAuthenticator& frontendAuthenticator() {
    static FrontendAuthenticator handler;
    return handler;
}

FrontendLogoutHandler& frontendLogoutHandler() {
    static FrontendLogoutHandler handler;
    return handler;
}

bool& backendSessionActive() {
    static bool active = false;
    return active;
}

bool isBackendFeature(Feature feature) {
    switch (feature) {
        case Feature::AcceptOrders:
        case Feature::StoreOrders:
        case Feature::PrepTime:
        case Feature::OrderNotes:
        case Feature::MenuEdit:
        case Feature::ReplyReviews:
        case Feature::CustomerChat:
        case Feature::RefundReview:
        case Feature::Blacklist:
        case Feature::Ads:
        case Feature::FinanceReport:
        case Feature::UserLog:
            return true;
        default:
            return false;
    }
}

// 進入功能時把「功能名稱」和「選中的項目」加進頁面路徑（麵包屑），離開功能（任何 return）時移除
class FeatureCrumbs {
public:
    FeatureCrumbs(Feature feature, const std::string& item) : count_(item.empty() ? 1 : 2) {
        const FeatureName name = featureName(feature);
        pushPageTitle({name.zh, name.en});
        if (!item.empty()) {
            pushPageTitle({item, item});
        }
    }
    ~FeatureCrumbs() {
        for (int i = 0; i < count_; ++i) {
            popPageTitle();
        }
    }
    FeatureCrumbs(const FeatureCrumbs&) = delete;
    FeatureCrumbs& operator=(const FeatureCrumbs&) = delete;

private:
    int count_;
};

void showMissingBackendAuthenticator(Io& io) {
    clearScreen(io.out);
    for (const auto& line : box({paint(t("後台登入功能尚未設定。", "Store login is not configured."), color::RED)},
                                48, color::LINE)) {
        io.out << line << '\n';
    }
    readLine(io, t("按 Enter 返回 > ", "Press Enter to go back > "));
}

}  // namespace

FeatureName featureName(Feature feature) {
    switch (feature) {
        case Feature::Register: return {"帳號", "Account"};
        case Feature::Search: return {"搜尋", "Search"};
        case Feature::Menu: return {"菜單", "Menu"};
        case Feature::Filter: return {"篩選店家", "Filter"};
        case Feature::Reviews: return {"評論", "Reviews"};
        case Feature::Recommend: return {"推薦店家", "For you"};
        case Feature::Favorites: return {"收藏店家", "Favorites"};
        case Feature::Partners: return {"合作商家", "Partners"};
        case Feature::Roulette: return {"美食轉盤", "Roulette"};
        case Feature::Distance: return {"距離估算", "Distance"};
        case Feature::DeptRanking: return {"系所排行榜", "Dept. ranking"};
        case Feature::AbandonedDeals: return {"棄單 8 折", "Deals -20%"};
        case Feature::Cart: return {"購物車", "Cart"};
        case Feature::MergeOrder: return {"併單", "Merge orders"};
        case Feature::Discount: return {"自動折價", "Best price"};
        case Feature::Payment: return {"付款", "Payment"};
        case Feature::PlaceOrder: return {"送出訂單", "Place order"};
        case Feature::OrderHistory: return {"訂單與記帳", "My spending"};
        case Feature::DeliveryMap: return {"外送地圖", "Delivery map"};
        case Feature::PickupReminder: return {"取餐提醒", "Pickup alerts"};
        case Feature::ScheduledOrder: return {"預約訂餐", "Schedule"};
        case Feature::Complaint: return {"客訴", "Complain"};
        case Feature::AcceptOrders: return {"接單", "New orders"};
        case Feature::StoreOrders: return {"訂單紀錄", "Order records"};
        case Feature::PrepTime: return {"備餐時間", "Prep time"};
        case Feature::OrderNotes: return {"訂單備註", "Notes"};
        case Feature::MenuEdit: return {"菜單與庫存", "Menu & stock"};
        case Feature::ReplyReviews: return {"回覆評論", "Reply reviews"};
        case Feature::CustomerChat: return {"顧客訊息", "Messages"};
        case Feature::RefundReview: return {"退款審核", "Refunds"};
        case Feature::Blacklist: return {"奧客紀錄", "Blacklist"};
        case Feature::Ads: return {"廣告投放", "Advertising"};
        case Feature::FinanceReport: return {"財務報表", "Finance"};
        case Feature::UserLog: return {"使用者紀錄", "User logs"};
    }
    return {"未知功能", "Unknown feature"};
}

void registerFeature(Feature feature, Handler handler) {
    registry()[feature] = std::move(handler);
}

bool isRegistered(Feature feature) { return registry().contains(feature); }

void setBackendAccessHandlers(BackendAuthenticator authenticate, BackendLogoutHandler logout) {
    backendAuthenticator() = std::move(authenticate);
    backendLogoutHandler() = std::move(logout);
}

void runWithBackendAccess(Io& io, Handler handler) {
    const bool ownsSession = !backendSessionActive();
    if (ownsSession) {
        if (!backendAuthenticator()) {
            showMissingBackendAuthenticator(io);
            return;
        }
        if (!backendAuthenticator()(io)) {
            return;
        }
        backendSessionActive() = true;
    }

    handler(io);

    if (ownsSession) {
        backendSessionActive() = false;
        if (backendLogoutHandler()) {
            backendLogoutHandler()();
        }
    }
}

void setFrontendAccessHandlers(FrontendAuthenticator authenticate, FrontendLogoutHandler logout) {
    frontendAuthenticator() = std::move(authenticate);
    frontendLogoutHandler() = std::move(logout);
}

void runWithFrontendAccess(Io& io, Handler handler) {
    if (frontendAuthenticator() && !frontendAuthenticator()(io)) {
        return;
    }
    handler(io);
    if (frontendLogoutHandler()) {
        frontendLogoutHandler()();
    }
}

void openFeature(Io& io, Feature feature, const std::string& item) {
    currentItem = item;
    const FeatureCrumbs crumbs(feature, item);
    if (isBackendFeature(feature)) {
        runWithBackendAccess(io, [feature, item](Io& authorizedIo) {
            const auto it = registry().find(feature);
            if (it != registry().end()) {
                it->second(authorizedIo);
                return;
            }
            const FeatureName name = featureName(feature);
            clearScreen(authorizedIo.out);
            const std::string title = t(name.zh, name.en) + (item.empty() ? "" : "：" + item);
            for (const auto& line :
                 box({"", paint(t("這個功能還沒開放，敬請期待！", "This feature is coming soon."), color::YELLOW), ""},
                     48, color::LINE, title)) {
                authorizedIo.out << line << '\n';
            }
            readLine(authorizedIo, t("按 Enter 返回 > ", "Press Enter to go back > "));
        });
        return;
    }
    const auto it = registry().find(feature);
    if (it != registry().end()) {
        it->second(io);
        return;
    }
    const FeatureName name = featureName(feature);
    clearScreen(io.out);
    const std::string title = t(name.zh, name.en) + (item.empty() ? "" : "：" + item);
    for (const auto& line : box({"", paint(t("這個功能還沒開放，敬請期待！", "This feature is coming soon."), color::YELLOW), ""},
                                48, color::LINE, title)) {
        io.out << line << '\n';
    }
    readLine(io, t("按 Enter 返回 > ", "Press Enter to go back > "));
}

const std::string& selectedItem() { return currentItem; }

Action opener(Feature feature, const std::string& item) {
    return [feature, item](Io& io) { openFeature(io, feature, item); };
}

}  // namespace ui
