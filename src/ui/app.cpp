#include "ui/app.h"

#include <chrono>
#include <cstddef>
#include <string>
#include <utility>

#include "ui/features.h"

namespace ui {

namespace {


// 示範資料：讓介面在其他模組完成前也能展示，模組接上後用 setHomeData / setDashboard 換掉
HomeData demoHome() {
    HomeData d;
    d.location = "台大總圖";
    d.reminders = 2;
    d.recommended = {
        {"🍱", "椰林雞腿便當", 48, 320, 15, 10, 350, "滿 $150 折 $20"},
        {"🍜", "醉月拉麵", 46, 210, 22, 15, 600, "第二碗半價"},
        {"🧋", "舟山路手搖", 47, 540, 12, 0, 200, "免外送費"},
    };
    d.history = {
        {"椰林雞腿便當", "雞腿便當", 100},
        {"活大早午餐", "總匯三明治", 65},
        {"溫州街滷味", "綜合滷味", 120},
        {"舟山路手搖", "珍珠奶茶", 55},
    };
    d.ranking = {{"資工系", 128}, {"電機系", 96}, {"經濟系", 71}};
    d.adTitle = "笑嘻嘻";  // 標題要跟 menu 的店名一樣，點廣告才會直接開那家店的菜單
    d.adDetail = "118巷港式撈麵・牛肉撈麵 $130";
    d.deliveryMinutes = 12;
    return d;
}

StoreDashboard demoDashboard() {
    StoreDashboard d;
    d.storeName = "椰林雞腿便當";
    d.pending = {
        {"#1024", "雞腿便當 ×2", 200, true, "不要辣"},
        {"#1025", "排骨便當、滷蛋", 115, false, ""},
        {"#1026", "控肉便當 ×3", 285, true, "餐具不用"},
    };
    d.todayRevenue = 12340;
    d.todayOrders = 58;
    d.rating10 = 48;
    d.newReviews = 3;
    d.unreadMessages = 2;
    d.pendingRefunds = 1;
    d.lowStock = {"滷蛋 剩 3", "雞腿 剩 5"};
    return d;
}

HomeData& home() {
    static HomeData data = demoHome();
    return data;
}


std::function<int()>& reminderCounter() {
    static std::function<int()> counter;
    return counter;
}

std::function<int()>& revenueCounter() {
    static std::function<int()> counter;
    return counter;
}

std::function<int()>& ratingCounter() {
    static std::function<int()> counter;
    return counter;
}

std::function<int()>& pendingReviewCounter() {
    static std::function<int()> counter;
    return counter;
}

std::function<int()>& pendingRefundCounter() {
    static std::function<int()> counter;
    return counter;
}

std::function<int()>& customerUnreadMessageCounter() {
    static std::function<int()> counter;
    return counter;
}

std::function<int()>& unreadMessageCounter() {
    static std::function<int()> counter;
    return counter;
}

std::function<int()>& orderCountCounter() {
    static std::function<int()> counter;
    return counter;
}

std::function<std::vector<PendingOrder>()>& pendingOrdersProvider() {
    static std::function<std::vector<PendingOrder>()> provider;
    return provider;
}

std::function<std::vector<StoreCard>()>& recommendedProvider() {
    static std::function<std::vector<StoreCard>()> provider;
    return provider;
}

std::function<std::vector<PastOrder>()>& orderAgainProvider() {
    static std::function<std::vector<PastOrder>()> provider;
    return provider;
}

std::function<std::string()>& locationProvider() {
    static std::function<std::string()> provider;
    return provider;
}

std::function<CartSummary()>& cartSummaryProvider() {
    static std::function<CartSummary()> provider;
    return provider;
}

std::function<std::vector<std::string>()>& lowStockProvider() {
    static std::function<std::vector<std::string>()> provider;
    return provider;
}

StoreDashboard& dashboard() {
    static StoreDashboard data = demoDashboard();
    return data;
}

std::string& backendStoreName() {
    static std::string name;
    return name;
}

// 12340 → "$12,340"
std::string money(int amount) {
    std::string digits = std::to_string(amount < 0 ? -amount : amount);
    for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) {
        digits.insert(static_cast<std::size_t>(i), ",");
    }
    return (amount < 0 ? "-$" : "$") + digits;
}

std::string rating(int rating10) {
    return std::to_string(rating10 / 10) + "." + std::to_string(rating10 % 10);
}

std::string titleBar(const std::string& left, const std::string& right, const char* style) {
    const std::string text = " " + left;
    const std::size_t used = displayWidth(text) + displayWidth(right) + 1;
    const std::size_t gap = used < screenWidth() ? screenWidth() - used : 1;
    return paint(text + std::string(gap, ' ') + right + " ", style);
}

// 左邊放標題、右邊放「看全部 →」這類連結
std::string sectionTitle(const std::string& left, const std::string& right) {
    return padRight(paint(left, color::BOLD), screenWidth() - displayWidth(right)) + right;
}

// 一排圖示按鈕：上面「號碼 圖示」，下面小字說明
struct IconButton {
    std::string icon;
    std::string zh;
    std::string en;
    Action action;
};
Block iconRow(Hotkeys& keys, const std::vector<IconButton>& buttons) {
    const std::size_t cell = screenWidth() / buttons.size();
    std::string top;
    std::string bottom;
    for (const auto& b : buttons) {
        top += center(keys.add(b.action) + " " + b.icon, cell);
        bottom += center(paint(fit(t(b.zh, b.en), cell - 1), color::GRAY), cell);
    }
    return {top, bottom};
}

// 一排 count 張卡片、中間隔 gap 格，平分整個畫面寬度時第 index 張的寬度（92 格時跟以前一樣：3 張 30、4 張 22、2 張 45）；
// 全螢幕時除不盡的幾格給最後一張，右邊不留白
std::size_t cardWidth(std::size_t count, std::size_t gap, std::size_t index) {
    const std::size_t width = (screenWidth() - (count - 1) * gap) / count;
    const std::size_t rest = screenWidth() - (count - 1) * gap - width * count;
    return width + (fullScreenEnabled() && index + 1 == count ? rest : 0);
}

// 廣告、待接訂單這種左邊的大框：右邊留給 33 格的排行榜／訊息卡（92 格時是 58）
std::size_t leftPanelWidth() { return screenWidth() - 34; }

Block append(Block a, const Block& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

// ── 前台各區塊 ──

Block topBar(Hotkeys& keys) {
    const HomeData& d = home();
    const int reminders = reminderCounter() ? reminderCounter()() : d.reminders;
    const std::string bell = keys.add(opener(Feature::PickupReminder)) + " 🔔" +
                             (reminders > 0 ? paint(std::to_string(reminders), color::RED) : "");
    std::string location = locationProvider() ? locationProvider()() : d.location;
    if (location.empty()) {
        location = d.location;
    }
    location = fit(location, 12);  // 左半邊只有 30 格，資料檔裡的名稱再長也不會把搜尋框擠歪
    const std::string place = keys.add(opener(Feature::Distance, location)) + " 📍 " + location + " ▾";
    const Block left = {"", bell + "   " + place, ""};
    const Block search = card(keys, opener(Feature::Search),
                              {"🔍 " + paint(t("搜尋店家、餐點…", "Search stores or dishes..."), color::GRAY)},
                              36 + screenWidth() - LEGACY_WIDTH, color::LINE);  // 畫面變寬時搜尋框跟著變寬
    // 號碼要照畫面順序登記，所以每個 keys.add 分開寫（同一個運算式裡的呼叫順序不保證）
    std::string icons = keys.add(opener(Feature::Filter)) + " 🎯   ";
    icons += keys.add(opener(Feature::Favorites)) + " 💖   ";
    icons += keys.add(opener(Feature::Register)) + " 👤";
    const Block right = {"", icons, ""};
    // 讓右邊的圖示貼齊螢幕右緣
    const std::size_t leftWidth = 30;
    const std::size_t rightWidth = displayWidth(icons);
    Block leftPadded;
    for (const auto& line : left) {
        leftPadded.push_back(padRight(line, leftWidth));
    }
    Block result = beside({leftPadded, search}, 1);
    for (std::size_t i = 0; i < result.size(); ++i) {
        result[i] = padRight(result[i], screenWidth() - rightWidth) + right[i];
    }
    return result;
}

Block categories(Hotkeys& keys) {
    struct Category {
        std::string icon, zh, en;
    };
    const std::vector<Category> list = {
        {"🍱", "便當", "Bento"}, {"🍜", "麵食", "Noodles"}, {"🍔", "速食", "Fast food"}, {"🧋", "飲料", "Drinks"},
        {"🥗", "輕食", "Salad"}, {"🍰", "甜點", "Dessert"}, {"🍳", "早餐", "Breakfast"}, {"🍲", "火鍋", "Hot pot"},
    };
    std::vector<IconButton> buttons;
    for (const auto& c : list) {
        buttons.push_back({c.icon, c.zh, c.en, opener(Feature::Filter, t(c.zh, c.en))});
    }
    return iconRow(keys, buttons);
}

Block storeCard(Hotkeys& keys, const StoreCard& s, std::size_t width) {
    const std::size_t inner = width - 4;
    Block content = {
        s.icon + " " + paint(fit(s.name, inner - 6), color::BOLD),
        // 還沒有評論（reviews 是 0）就不顯示星等，免得出現「⭐ 0.0 (0)」
        (s.reviews > 0 ? "⭐ " + rating(s.rating10) + paint(" (" + std::to_string(s.reviews) + ")", color::GRAY)
                       : paint(t("尚無評論", "No reviews"), color::GRAY)) +
            "  🛵 " + std::to_string(s.minutes) + t(" 分", " min"),
        // 0 m（店就在顧客設定的那一區）顯示「就在附近」，其他照原本顯示公尺數
        paint(t("外送 ", "Fee ") + money(s.fee) + " · " +
                  (s.distanceM == 0 ? t("就在附近", "Nearby") : std::to_string(s.distanceM) + " m"),
              color::GRAY),
        s.promo.empty() ? "" : paint("🎁 " + fit(s.promo, inner - 3), color::RED),
    };
    return card(keys, opener(Feature::Menu, s.name), content, width, color::LINE);
}

Block recommended(Hotkeys& keys) {
    Block result = {sectionTitle("⭐ " + t("為你推薦", "Recommended for you"),
                                 keys.add(opener(Feature::Recommend)) + t(" 看全部 →", " See all →"))};
    const std::vector<StoreCard> stores = recommendedProvider() ? recommendedProvider()() : home().recommended;
    std::vector<Block> cards;
    for (std::size_t i = 0; i < stores.size() && i < 3; ++i) {
        cards.push_back(storeCard(keys, stores[i], cardWidth(3, 1, i)));
    }
    return append(result, beside(cards, 1));
}

Block quickActions(Hotkeys& keys) {
    // 店家訊息的未讀數跟 🔔 一樣用紅字接在圖示後面；沒有未讀或沒設定 counter 時只顯示圖示
    const int unread = customerUnreadMessageCounter() ? customerUnreadMessageCounter()() : 0;
    const std::string messageIcon = "📩" + (unread > 0 ? paint(std::to_string(unread), color::RED) : "");
    return iconRow(keys, {
                             {"🎰", "轉盤", "Roulette", opener(Feature::Roulette)},
                             {"🔥", "8折棄單", "Deals", opener(Feature::AbandonedDeals)},
                             {"🤝", "合作商家", "Partners", opener(Feature::Partners)},
                             {"💰", "折價券", "Coupons", opener(Feature::Discount)},
                             {"👥", "併單", "Merge", opener(Feature::MergeOrder)},
                             {"⏰", "預約訂餐", "Schedule", opener(Feature::ScheduledOrder)},
                             {"💬", "評論", "Reviews", opener(Feature::Reviews)},
                             {"💳", "付款", "Payment", opener(Feature::Payment)},
                             {"📢", "客訴", "Help", opener(Feature::Complaint)},
                             {messageIcon, "店家訊息", "Messages", opener(Feature::StoreChat)},
                         });
}

Block history(Hotkeys& keys) {
    Block result = {sectionTitle("🧾 " + t("再點一次", "Order again"),
                                 keys.add(opener(Feature::OrderHistory)) + t(" 訂單與記帳 →", " History →"))};
    const std::vector<PastOrder> orders = orderAgainProvider() ? orderAgainProvider()() : home().history;
    std::vector<Block> cards;
    // 固定 4 格、各佔一個號碼：訂單少於 4 筆時，後面的號碼（廣告、排行榜、購物車…）也不會跟著變
    for (std::size_t i = 0; i < 4; ++i) {
        if (i < orders.size()) {
            const PastOrder& o = orders[i];
            cards.push_back(card(keys, opener(Feature::Menu, o.store),
                                 {fit(o.store, 14), paint(fit(o.item, 11) + " " + money(o.price), color::GRAY)},
                                 cardWidth(4, 1, i), color::LINE));
        } else if (orders.empty() && i == 0) {
            cards.push_back(card(keys, opener(Feature::Menu),
                                 {t("還沒有訂單", "No orders yet"), paint(t("去逛逛店家 →", "Browse stores →"), color::GRAY)},
                                 cardWidth(4, 1, i), color::LINE));
        } else {
            cards.push_back(card(keys, opener(Feature::Menu),
                                 {paint(t("（空）", "(empty)"), color::GRAY), paint(t("逛逛店家 →", "Browse →"), color::GRAY)},
                                 cardWidth(4, 1, i), color::LINE));
        }
    }
    return append(result, beside(cards, 1));
}

Block adAndRanking(Hotkeys& keys) {
    const HomeData& d = home();
    Block ad;
    if (d.adTitle.empty()) {
        ad = box({"", paint(t("廣告版位招租中", "Ad space available"), color::GRAY), ""}, leftPanelWidth(), color::GREEN,
                 "AD");
    } else {
        // 廣告的 title 是「AD」、號碼在第一行，所以號碼另外放，按下時一樣整張變色
        const bool pressed = keys.isPressed(keys.nextNumber());
        ad = box({keys.add(opener(Feature::Menu, d.adTitle)) + " " + paint(d.adTitle, color::BOLD),
                  paint(d.adDetail, color::GREEN), paint(t("立即搶優惠 →", "Grab the deal →"), color::GRAY)},
                 leftPanelWidth(), pressed ? color::KEY : color::GREEN, "AD");
        if (pressed) {
            for (auto& line : ad) {
                line = pressedStyle(line);
            }
        }
    }
    const std::vector<std::string> medals = {"🥇", "🥈", "🥉"};
    Block ranks;
    for (std::size_t i = 0; i < 3; ++i) {
        ranks.push_back(i < d.ranking.size() ? medals[i] + " " + padRight(d.ranking[i].dept, 10) +
                                                   paint(std::to_string(d.ranking[i].orders) + t(" 單", " orders"),
                                                         color::GRAY)
                                             : "");
    }
    const Block rank =
        card(keys, opener(Feature::DeptRanking), ranks, 33, color::YELLOW, "🏆 " + t("系所排行榜", "Dept. ranking"));
    return beside({ad, rank}, 1);
}

Block bottomBar(Hotkeys& keys) {
    const HomeData& d = home();
    // 底列是一個框裡放三個號碼：外送進度一段、購物車＋結帳一段，按下時只把那一段變淡橘底
    const bool deliveryPressed = keys.isPressed(keys.nextNumber());
    // 有註冊外送倒數時，跟導覽列用同一份資料（這次重畫算出的 currentDelivery）；沒註冊時沿用 HomeData 的示範資料
    const DeliveryView view = currentDelivery();
    const int minutes = hasDeliveryProvider() ? (view.phase == DeliveryPhase::OnTheWay ? view.minutes : 0)
                                              : d.deliveryMinutes;
    const std::string status =
        minutes > 0
            ? paint(t("外送中・約 ", "On the way · ~") + std::to_string(minutes) + t(" 分鐘送達", " min"), color::GREEN)
        : hasDeliveryProvider() && view.phase == DeliveryPhase::Delivered
            ? paint(t("已送達", "Delivered"), color::GREEN)
            : paint(t("目前沒有外送中的訂單", "No active delivery"), color::GRAY);
    const std::string delivery = keys.add(opener(Feature::DeliveryMap)) + " 🛵 " +
                                 t("外送地圖｜", "Delivery map · ") + status;
    const int cartNumber = keys.nextNumber();
    // 有註冊 provider（cart 模組）時每次重畫都重新問一次，看得到剛加進購物車的餐點
    const CartSummary summary = cartSummaryProvider() ? cartSummaryProvider()() : CartSummary{d.cartCount, d.cartTotal};
    std::string cart = keys.add(opener(Feature::Cart)) + " 🛒 ";
    if (summary.items <= 0) {
        cart += paint(t("購物車是空的", "Cart is empty"), color::GRAY) + "   ";
    } else {
        cart += std::to_string(summary.items) + t(" 件", " items") +
                (summary.total ? " " + paint(money(*summary.total), color::BOLD) : "") + "   ";
    }
    cart += keys.add(opener(Feature::PlaceOrder)) + " " + paint(t(" 去結帳 → ", " Checkout → "), color::DARK_BAR);
    const bool cartPressed = keys.isPressed(cartNumber) || keys.isPressed(cartNumber + 1);
    const std::size_t inner = screenWidth() - 4;
    const std::string left = padRight(delivery, inner - displayWidth(cart));
    return box({(deliveryPressed ? pressedStyle(left) : left) + (cartPressed ? pressedStyle(cart) : cart)},
               screenWidth(), deliveryPressed || cartPressed ? color::KEY : color::LINE);
}

// ── 後台各區塊 ──

Block statCard(Hotkeys& keys, Feature feature, const std::string& title, const std::string& value,
               const std::string& sub, std::size_t index) {
    return card(keys, opener(feature), {paint(value, color::BOLD), paint(sub, color::GRAY)}, cardWidth(4, 1, index),
                color::LINE, title);
}

Block pendingOrders(Hotkeys& keys) {
    // 有註冊 provider 時用真的待接訂單，沒有時用示範資料；最多畫 3 筆，標題顯示總筆數
    const std::vector<PendingOrder> pending = pendingOrdersProvider() ? pendingOrdersProvider()() : dashboard().pending;
    const std::size_t WIDTH = leftPanelWidth();
    constexpr std::size_t MAX_SHOWN = 3;
    Block rows;
    bool anyPressed = false;
    for (std::size_t i = 0; i < pending.size() && i < MAX_SHOWN; ++i) {
        const PendingOrder& o = pending[i];
        // 每筆訂單（號碼那行＋備註那行）是一個按鈕，按下時這兩行變淡橘底
        const bool pressed = keys.isPressed(keys.nextNumber());
        anyPressed = anyPressed || pressed;
        const std::string mode = o.delivery ? t("🛵 外送", "🛵 Delivery") : t("🥡 自取", "🥡 Pickup");
        const Block order = {keys.add(opener(Feature::AcceptOrders, o.id)) + " " + paint(o.id, color::BOLD) + "  " +
                                 padRight(fit(o.items, 18), 18) + " " + padRight(money(o.price), 6) + "  " + mode,
                             paint("     " + (o.note.empty() ? t("（無備註）", "(no note)") : t("備註：", "Note: ") + o.note),
                             color::GRAY)};
        for (const auto& line : order) {
            rows.push_back(pressed ? pressedStyle(padRight(line, WIDTH - 4)) : line);
        }
    }
    if (pending.empty()) {
        rows.push_back(paint(t("目前沒有待接訂單", "No pending orders"), color::GRAY));
    }
    return box(rows, WIDTH, anyPressed ? color::KEY : color::LINE,
               "📥 " + t("待接訂單", "New orders") + " (" + std::to_string(pending.size()) + ")");
}

Block inbox(Hotkeys& keys) {
    const StoreDashboard& d = dashboard();
    const int pendingRefunds = pendingRefundCounter() ? pendingRefundCounter()() : d.pendingRefunds;
    const int unreadMessages = unreadMessageCounter() ? unreadMessageCounter()() : d.unreadMessages;
    const Block messages = card(keys, opener(Feature::CustomerChat),
                                {paint(std::to_string(unreadMessages) + t(" 則未讀", " unread"), color::BOLD)}, 33,
                                color::LINE, "📩 " + t("顧客訊息", "Messages"));
    const Block refunds = card(keys, opener(Feature::RefundReview),
                               {paint(std::to_string(pendingRefunds) + t(" 件待審核", " to review"), color::BOLD)},
                               33, color::RED, "💵 " + t("客訴退款", "Refunds"));
    return append(messages, refunds);
}

}  // namespace

void setHomeData(const HomeData& data) { home() = data; }

void setDashboard(const StoreDashboard& data) { dashboard() = data; }

void setHomeAdvertisement(const std::string& title, const std::string& detail) {
    home().adTitle = title;
    home().adDetail = detail;
}

void setBackendStoreName(const std::string& name) { backendStoreName() = name; }

void setRanking(const std::vector<RankEntry>& ranking) { home().ranking = ranking; }


void setRecommended(const std::vector<StoreCard>& stores) {
    home().recommended = stores;
    recommendedProvider() = nullptr;  // 最後設定的為準
}

void setRecommendedProvider(std::function<std::vector<StoreCard>()> provider) {
    recommendedProvider() = std::move(provider);
}

void setOrderAgainProvider(std::function<std::vector<PastOrder>()> provider) {
    orderAgainProvider() = std::move(provider);
}

void setLocationProvider(std::function<std::string()> provider) { locationProvider() = std::move(provider); }

void setReminderCounter(std::function<int()> counter) { reminderCounter() = std::move(counter); }

void setRevenueCounter(std::function<int()> counter) { revenueCounter() = std::move(counter); }

void setRatingCounter(std::function<int()> counter) { ratingCounter() = std::move(counter); }

void setPendingReviewCounter(std::function<int()> counter) { pendingReviewCounter() = std::move(counter); }

void setPendingRefundCounter(std::function<int()> counter) { pendingRefundCounter() = std::move(counter); }
void setUnreadMessageCounter(std::function<int()> counter) { unreadMessageCounter() = std::move(counter); }
void setCustomerUnreadMessageCounter(std::function<int()> counter) {
    customerUnreadMessageCounter() = std::move(counter);
}

void setOrderCountCounter(std::function<int()> counter) { orderCountCounter() = std::move(counter); }

void setPendingOrdersProvider(std::function<std::vector<PendingOrder>()> provider) {
    pendingOrdersProvider() = std::move(provider);
}

void setCartSummaryProvider(std::function<CartSummary()> provider) { cartSummaryProvider() = std::move(provider); }

void setLowStockProvider(std::function<std::vector<std::string>()> provider) {
    lowStockProvider() = std::move(provider);
}

// 首頁最下面「重新偵測畫面大小」（只有全螢幕時才有；號碼排在最後，原本的號碼都不變），貼齊右邊
Block redetectRow(Hotkeys& keys) {
    if (!fullScreenEnabled()) {
        return {};
    }
    const std::string button = keys.add([](Io& io) {
                                   clearScreen(io.out);
                                   detectScreenSize(io, t("按 Enter 重新偵測畫面大小 > ", "Press Enter to detect the screen size > "));
                               }) +
                               " 📐 " + paint(t("重新偵測畫面大小", "Detect screen size"), color::GRAY);
    return {padRight("", screenWidth() - displayWidth(button)) + button};
}

Block renderFrontend(Hotkeys& keys) {
    Block screen = {titleBar("🍱 " + t("台大點餐", "NTU Eats"), t("前台", "Customer"), color::DARK_BAR)};
    screen = append(screen, topBar(keys));
    screen = append(screen, categories(keys));
    screen.push_back(rule(screenWidth()));
    screen = append(screen, recommended(keys));
    screen = append(screen, quickActions(keys));
    screen.push_back(rule(screenWidth()));
    screen = append(screen, history(keys));
    screen = append(screen, adAndRanking(keys));
    screen = append(screen, bottomBar(keys));
    return append(screen, redetectRow(keys));
}

Block renderBackend(Hotkeys& keys) {
    const StoreDashboard& d = dashboard();
    const std::string storeName = backendStoreName().empty() ? d.storeName : backendStoreName();
    const int revenue = revenueCounter() ? revenueCounter()() : d.todayRevenue;
    const int rating10 = ratingCounter() ? ratingCounter()() : d.rating10;
    const int pendingReviews = pendingReviewCounter() ? pendingReviewCounter()() : d.newReviews;
    const int todayOrders = orderCountCounter() ? orderCountCounter()() : d.todayOrders;
    const std::vector<std::string> lowStock = lowStockProvider() ? lowStockProvider()() : d.lowStock;
    Block screen = {titleBar("🏪 " + t("台大點餐｜店家後台", "NTU Eats | Store admin"), storeName, color::NAVY_BAR), ""};
    screen = append(screen, beside({
                                statCard(keys, Feature::FinanceReport, "💵 " + t("今日營收", "Revenue"),
                                         money(revenue), t("財務報表 →", "Finance →"), 0),
                                statCard(keys, Feature::StoreOrders, "📦 " + t("今日訂單", "Orders"),
                                         std::to_string(todayOrders) + t(" 單", ""), t("訂單紀錄 →", "Records →"), 1),
                                statCard(keys, Feature::ReplyReviews, "⭐ " + t("店家評分", "Rating"),
                                         rating10 > 0 ? rating(rating10) : t("尚無評論", "No reviews"),
                                         std::to_string(pendingReviews) + t(" 則評論待回覆", " to reply"), 2),
                                statCard(keys, Feature::UserLog, "📈 " + t("使用者紀錄", "User logs"),
                                         t("顧客行為", "Customers"), t("查看分析 →", "Analysis →"), 3),
                            }));
    screen = append(screen, beside({pendingOrders(keys), inbox(keys)}));
    std::string stock;
    for (const auto& item : lowStock) {
        stock += (stock.empty() ? "" : "、") + item;
    }
    if (!stock.empty()) {
        const bool pressed = keys.isPressed(keys.nextNumber());
        const std::string line =
            keys.add(opener(Feature::MenuEdit)) + " " + paint("🥡 " + t("庫存不足：", "Low stock: ") + stock, color::RED);
        screen.push_back(pressed ? pressedStyle(line) : line);
    }
    screen.push_back(rule(screenWidth()));
    screen = append(screen, iconRow(keys, {
                                            {"⏰", "備餐時間", "Prep time", opener(Feature::PrepTime)},
                                            {"📝", "訂單備註", "Notes", opener(Feature::OrderNotes)},
                                            {"📋", "菜單庫存", "Menu", opener(Feature::MenuEdit)},
                                            {"📣", "廣告投放", "Ads", opener(Feature::Ads)},
                                            {"🚫", "奧客紀錄", "Blacklist", opener(Feature::Blacklist)},
                                        }));
    return append(screen, redetectRow(keys));
}

void runFrontend(Io& io) {
    // 外送倒數只在前台顯示：進前台時開啟，離開時（任何 return）關掉，後台和入口畫面不受影響
    struct CountdownScope {
        CountdownScope() { setDeliveryCountdownVisible(true); }
        ~CountdownScope() { setDeliveryCountdownVisible(false); }
    } countdown;
    runWithFrontendAccess(io, [](Io& frontendIo) { runHome(frontendIo, renderFrontend, {"首頁", "Home"}); });
}

void runBackend(Io& io) {
    runWithBackendAccess(io, [](Io& backendIo) { runHome(backendIo, renderBackend, {"後台首頁", "Dashboard"}); });
}

// 開場顯示「按 Enter 開始」之後，等多久才送出視窗大小查詢
constexpr std::chrono::milliseconds START_DETECT_DELAY{500};

void runApp(Io& io) {
    if (fullScreenEnabled()) {
        // 先只顯示「按 Enter 開始」（還不知道視窗多大，用 100×40 估計置中），按 Enter 時同時偵測；
        // 開場動畫等量到大小再播，才能依視窗置中。偵測時輸入結束就直接離開
        const std::string prompt = t("按 Enter 開始", "Press Enter to start");
        const std::size_t width = DEFAULT_SCREEN.cols - 1;
        const std::size_t left = (width - std::min(width, displayWidth(prompt))) / 2;
        const auto showPrompt = [&] {
            clearScreen(io.out);
            io.out << "\x1b[" << DEFAULT_SCREEN.rows / 2 << ";1H" << std::string(left, ' ') << paint(prompt, color::GRAY)
                   << std::flush;
        };
        showPrompt();
        // 等一下再送查詢：實測 Windows Terminal 剛開時視窗還沒放大到最大，馬上問會量到 100×40（等 200 毫秒就正確，留一些餘裕）；
        // 放大後再畫一次，不然放大多出來的列不是白底
        sleepFor(START_DETECT_DELAY);
        showPrompt();
        if (!detectScreenSize(io, "")) {
            restoreTerminal(io.out);
            return;
        }
    }
    playSplash(io.out);
    runScreen(io, [](Hotkeys& keys) {
        Block screen = {titleBar("🍱 " + t("台大點餐", "NTU Eats"), t("台大專屬的訂餐平台", "Food ordering for NTU"),
                                 color::DARK_BAR),
                        ""};
        const Block customer = card(keys, runFrontend,
                                    {"", "🙋 " + paint(t("我是顧客", "I'm a customer"), color::BOLD),
                                     paint(t("    找美食、點餐、追蹤外送", "    Explore, order, track"), color::GRAY), ""},
                                    cardWidth(2, 2, 0), color::LINE);
        const Block store = card(keys, runBackend,
                                 {"", "🏪 " + paint(t("我是店家", "I'm a store"), color::BOLD),
                                  paint(t("    接單、管理菜單、看報表", "    Orders, menu, reports"), color::GRAY), ""},
                                 cardWidth(2, 2, 1), color::LINE);
        return append(screen, beside({customer, store}, 2));
    });
    restoreTerminal(io.out);
}

}  // namespace ui
