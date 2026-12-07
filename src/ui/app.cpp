#include "ui/app.h"

#include <cstddef>
#include <string>
#include <utility>

#include "ui/features.h"

namespace ui {

namespace {

constexpr std::size_t SCREEN_WIDTH = 92;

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
    d.cartCount = 2;
    d.cartTotal = 230;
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
    const std::size_t gap = used < SCREEN_WIDTH ? SCREEN_WIDTH - used : 1;
    return paint(text + std::string(gap, ' ') + right + " ", style);
}

// 左邊放標題、右邊放「看全部 →」這類連結
std::string sectionTitle(const std::string& left, const std::string& right) {
    return padRight(paint(left, color::BOLD), SCREEN_WIDTH - displayWidth(right)) + right;
}

// 一排圖示按鈕：上面「號碼 圖示」，下面小字說明
struct IconButton {
    std::string icon;
    std::string zh;
    std::string en;
    Action action;
};
Block iconRow(Hotkeys& keys, const std::vector<IconButton>& buttons) {
    const std::size_t cell = SCREEN_WIDTH / buttons.size();
    std::string top;
    std::string bottom;
    for (const auto& b : buttons) {
        top += center(keys.add(b.action) + " " + b.icon, cell);
        bottom += center(paint(fit(t(b.zh, b.en), cell - 1), color::GRAY), cell);
    }
    return {top, bottom};
}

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
    const std::string place = keys.add(opener(Feature::Distance, d.location)) + " 📍 " + d.location + " ▾";
    const Block left = {"", bell + "   " + place, ""};
    const Block search = box({keys.add(opener(Feature::Search)) + " 🔍 " +
                              paint(t("搜尋店家、餐點…", "Search stores or dishes..."), color::GRAY)},
                             36, color::LINE);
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
        result[i] = padRight(result[i], SCREEN_WIDTH - rightWidth) + right[i];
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
        keys.add(opener(Feature::Menu, s.name)) + " " + s.icon + " " + paint(fit(s.name, inner - 6), color::BOLD),
        // 還沒有評論（reviews 是 0）就不顯示星等，免得出現「⭐ 0.0 (0)」
        (s.reviews > 0 ? "⭐ " + rating(s.rating10) + paint(" (" + std::to_string(s.reviews) + ")", color::GRAY)
                       : paint(t("尚無評論", "No reviews"), color::GRAY)) +
            "  🛵 " + std::to_string(s.minutes) + t(" 分", " min"),
        paint(t("外送 ", "Fee ") + money(s.fee) + " · " + std::to_string(s.distanceM) + " m", color::GRAY),
        s.promo.empty() ? "" : paint("🎁 " + fit(s.promo, inner - 3), color::RED),
    };
    return box(content, width, color::LINE);
}

Block recommended(Hotkeys& keys) {
    Block result = {sectionTitle("⭐ " + t("為你推薦", "Recommended for you"),
                                 keys.add(opener(Feature::Recommend)) + t(" 看全部 →", " See all →"))};
    std::vector<Block> cards;
    for (std::size_t i = 0; i < home().recommended.size() && i < 3; ++i) {
        cards.push_back(storeCard(keys, home().recommended[i], 30));
    }
    return append(result, beside(cards, 1));
}

Block quickActions(Hotkeys& keys) {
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
                         });
}

Block history(Hotkeys& keys) {
    Block result = {sectionTitle("🧾 " + t("再點一次", "Order again"),
                                 keys.add(opener(Feature::OrderHistory)) + t(" 訂單與記帳 →", " History →"))};
    std::vector<Block> cards;
    for (std::size_t i = 0; i < home().history.size() && i < 4; ++i) {
        const PastOrder& o = home().history[i];
        cards.push_back(box({keys.add(opener(Feature::Menu, o.store)) + " " + fit(o.store, 14),
                             paint(fit(o.item, 11) + " " + money(o.price), color::GRAY)},
                            22, color::LINE));
    }
    return append(result, beside(cards, 1));
}

Block adAndRanking(Hotkeys& keys) {
    const HomeData& d = home();
    Block ad;
    if (d.adTitle.empty()) {
        ad = box({"", paint(t("廣告版位招租中", "Ad space available"), color::GRAY), ""}, 58, color::GREEN, "AD");
    } else {
        ad = box({keys.add(opener(Feature::Menu, d.adTitle)) + " " + paint(d.adTitle, color::BOLD),
                  paint(d.adDetail, color::GREEN), paint(t("立即搶優惠 →", "Grab the deal →"), color::GRAY)},
                 58, color::GREEN, "AD");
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
        box(ranks, 33, color::YELLOW, keys.add(opener(Feature::DeptRanking)) + " 🏆 " + t("系所排行榜", "Dept. ranking"));
    return beside({ad, rank}, 1);
}

Block bottomBar(Hotkeys& keys) {
    const HomeData& d = home();
    const std::string delivery =
        keys.add(opener(Feature::DeliveryMap)) + " 🛵 " +
        (d.deliveryMinutes > 0
             ? paint(t("外送中・約 ", "On the way · ") + std::to_string(d.deliveryMinutes) + t(" 分鐘抵達", " min"),
                     color::GREEN)
             : paint(t("目前沒有外送中的訂單", "No active delivery"), color::GRAY));
    std::string cart = keys.add(opener(Feature::Cart)) + " 🛒 " + std::to_string(d.cartCount) +
                       t(" 件 ", " items ") + paint(money(d.cartTotal), color::BOLD) + "   ";
    cart += keys.add(opener(Feature::PlaceOrder)) + " " + paint(t(" 去結帳 → ", " Checkout → "), color::DARK_BAR);
    const std::size_t inner = SCREEN_WIDTH - 4;
    return box({padRight(delivery, inner - displayWidth(cart)) + cart}, SCREEN_WIDTH, color::LINE);
}

// ── 後台各區塊 ──

Block statCard(Hotkeys& keys, Feature feature, const std::string& title, const std::string& value,
               const std::string& sub) {
    return box({paint(value, color::BOLD), paint(sub, color::GRAY)}, 22, color::LINE,
               keys.add(opener(feature)) + " " + title);
}

Block pendingOrders(Hotkeys& keys) {
    const StoreDashboard& d = dashboard();
    Block rows;
    for (const auto& o : d.pending) {
        const std::string mode = o.delivery ? t("🛵 外送", "🛵 Delivery") : t("🥡 自取", "🥡 Pickup");
        rows.push_back(keys.add(opener(Feature::AcceptOrders, o.id)) + " " + paint(o.id, color::BOLD) + "  " +
                       padRight(fit(o.items, 18), 18) + " " + padRight(money(o.price), 6) + "  " + mode);
        rows.push_back(paint("     " + (o.note.empty() ? t("（無備註）", "(no note)") : t("備註：", "Note: ") + o.note),
                             color::GRAY));
    }
    if (d.pending.empty()) {
        rows.push_back(paint(t("目前沒有待接訂單", "No pending orders"), color::GRAY));
    }
    return box(rows, 58, color::LINE,
               "📥 " + t("待接訂單", "New orders") + " (" + std::to_string(d.pending.size()) + ")");
}

Block inbox(Hotkeys& keys) {
    const StoreDashboard& d = dashboard();
    const Block messages = box({paint(std::to_string(d.unreadMessages) + t(" 則未讀", " unread"), color::BOLD)}, 33,
                               color::LINE, keys.add(opener(Feature::CustomerChat)) + " 📩 " + t("顧客訊息", "Messages"));
    const Block refunds = box({paint(std::to_string(d.pendingRefunds) + t(" 件待審核", " to review"), color::BOLD)},
                              33, color::RED, keys.add(opener(Feature::RefundReview)) + " 💵 " + t("客訴退款", "Refunds"));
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

void setRecommended(const std::vector<StoreCard>& stores) { home().recommended = stores; }

void setReminderCounter(std::function<int()> counter) { reminderCounter() = std::move(counter); }

Block renderFrontend(Hotkeys& keys) {
    Block screen = {titleBar("🍱 " + t("台大點餐", "NTU Eats"), t("前台", "Customer"), color::DARK_BAR)};
    screen = append(screen, topBar(keys));
    screen = append(screen, categories(keys));
    screen.push_back(rule(SCREEN_WIDTH));
    screen = append(screen, recommended(keys));
    screen = append(screen, quickActions(keys));
    screen.push_back(rule(SCREEN_WIDTH));
    screen = append(screen, history(keys));
    screen = append(screen, adAndRanking(keys));
    return append(screen, bottomBar(keys));
}

Block renderBackend(Hotkeys& keys) {
    const StoreDashboard& d = dashboard();
    const std::string storeName = backendStoreName().empty() ? d.storeName : backendStoreName();
    Block screen = {titleBar("🏪 " + t("台大點餐｜店家後台", "NTU Eats | Store admin"), storeName, color::NAVY_BAR), ""};
    screen = append(screen, beside({
                                statCard(keys, Feature::FinanceReport, "💵 " + t("今日營收", "Revenue"),
                                         money(d.todayRevenue), t("財務報表 →", "Finance →")),
                                statCard(keys, Feature::StoreOrders, "📦 " + t("今日訂單", "Orders"),
                                         std::to_string(d.todayOrders) + t(" 單", ""), t("訂單紀錄 →", "Records →")),
                                statCard(keys, Feature::ReplyReviews, "⭐ " + t("店家評分", "Rating"),
                                         rating(d.rating10),
                                         std::to_string(d.newReviews) + t(" 則新評論待回覆", " new reviews")),
                                statCard(keys, Feature::UserLog, "📈 " + t("使用者紀錄", "User logs"),
                                         t("顧客行為", "Customers"), t("查看分析 →", "Analysis →")),
                            }));
    screen = append(screen, beside({pendingOrders(keys), inbox(keys)}));
    std::string stock;
    for (const auto& item : d.lowStock) {
        stock += (stock.empty() ? "" : "、") + item;
    }
    if (!stock.empty()) {
        screen.push_back(keys.add(opener(Feature::MenuEdit)) + " " +
                         paint("🥡 " + t("庫存不足：", "Low stock: ") + stock, color::RED));
    }
    screen.push_back(rule(SCREEN_WIDTH));
    return append(screen, iconRow(keys, {
                                            {"⏰", "備餐時間", "Prep time", opener(Feature::PrepTime)},
                                            {"📝", "訂單備註", "Notes", opener(Feature::OrderNotes)},
                                            {"📋", "菜單庫存", "Menu", opener(Feature::MenuEdit)},
                                            {"📣", "廣告投放", "Ads", opener(Feature::Ads)},
                                            {"🚫", "奧客紀錄", "Blacklist", opener(Feature::Blacklist)},
                                        }));
}

void runFrontend(Io& io) {
    runWithFrontendAccess(io, [](Io& frontendIo) { runScreen(frontendIo, renderFrontend); });
}

void runBackend(Io& io) {
    runWithBackendAccess(io, [](Io& backendIo) { runScreen(backendIo, renderBackend); });
}

void runApp(Io& io) {
    runScreen(io, [](Hotkeys& keys) {
        Block screen = {titleBar("🍱 " + t("台大點餐", "NTU Eats"), t("台大專屬的訂餐平台", "Food ordering for NTU"),
                                 color::DARK_BAR),
                        ""};
        const Block customer = box({"", keys.add(runFrontend) + " 🙋 " + paint(t("我是顧客", "I'm a customer"), color::BOLD),
                                    paint(t("    找美食、點餐、追蹤外送", "    Explore, order, track"), color::GRAY), ""},
                                   45, color::LINE);
        const Block store = box({"", keys.add(runBackend) + " 🏪 " + paint(t("我是店家", "I'm a store"), color::BOLD),
                                 paint(t("    接單、管理菜單、看報表", "    Orders, menu, reports"), color::GRAY), ""},
                                45, color::LINE);
        return append(screen, beside({customer, store}, 2));
    });
    restoreTerminal(io.out);
}

}  // namespace ui
