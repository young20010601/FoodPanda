#include "schedule/screen.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

#include "account/account.h"
#include "common/input.h"
#include "menu/screen.h"
#include "payment/payment.h"
#include "payment/screen.h"
#include "ui/features.h"

namespace schedule {

namespace {

constexpr std::size_t BOX_WIDTH = 60;
constexpr std::size_t STORE_NAME_WIDTH = 14;  // 預約列表裡的店名欄
constexpr std::size_t ITEM_NAME_WIDTH = 30;
constexpr std::size_t PRICE_WIDTH = 7;

// 讀數字的結果：輸入了號碼、直接按 Enter、或輸入結束（EOF）
enum class Reply { Number, Empty, End };
struct NumberReply {
    Reply kind = Reply::End;
    int value = 0;
};

void printBlock(ui::Io& io, const ui::Block& block) {
    for (const auto& line : block) {
        io.out << line << '\n';
    }
}

void printError(ui::Io& io, const std::string& text) { io.out << ui::paint(text, ui::color::RED) << '\n'; }

// 一直問到輸入 min～max 的整數為止；直接按 Enter 或輸入結束時停下來
NumberReply askNumber(ui::Io& io, const std::string& prompt, int min, int max) {
    while (true) {
        const auto line = ui::readLine(io, prompt);
        if (!line) {
            return {Reply::End, 0};
        }
        if (line->find_first_not_of(' ') == std::string::npos) {
            return {Reply::Empty, 0};
        }
        if (const auto n = common::parseInt(*line); n && *n >= min && *n <= max) {
            return {Reply::Number, *n};
        }
        printError(io, ui::t("請輸入 " + std::to_string(min) + "～" + std::to_string(max) + " 的數字。",
                             "Please enter a number from " + std::to_string(min) + " to " + std::to_string(max) + "."));
    }
}

std::string padLeft(const std::string& text, std::size_t width) {
    const std::size_t w = ui::displayWidth(text);
    return w >= width ? text : std::string(width - w, ' ') + text;
}

std::string money(int amount) { return "$" + std::to_string(amount); }

// 「12/08（二）」
std::string dateLabel(std::chrono::local_days day) {
    static const std::vector<std::string> zh = {"日", "一", "二", "三", "四", "五", "六"};
    static const std::vector<std::string> en = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    const std::chrono::year_month_day ymd{day};
    const unsigned weekday = std::chrono::weekday{day}.c_encoding();  // 0 是星期日
    const auto two = [](unsigned n) { return (n < 10 ? "0" : "") + std::to_string(n); };
    return two(static_cast<unsigned>(ymd.month())) + "/" + two(static_cast<unsigned>(ymd.day())) +
           ui::t("（" + zh[weekday] + "）", "(" + en[weekday] + ")");
}

// 「12/08（二）12:00」
std::string shortTime(Minutes time) {
    const auto day = std::chrono::floor<std::chrono::days>(time);
    return dateLabel(day) + formatTime(time).substr(11);
}

const common::MenuItem* findItem(const common::Store* store, int itemId) {
    if (store == nullptr) {
        return nullptr;
    }
    for (const auto& item : store->items) {
        if (item.id == itemId) {
            return &item;
        }
    }
    return nullptr;
}

// 預約內容：每種餐點一行，最後是總價
ui::Block orderLines(const Reservation& r, const common::Store* store) {
    ui::Block lines;
    for (const auto& line : r.lines) {
        const common::MenuItem* item = findItem(store, line.itemId);
        const std::string name = item ? item->name : ui::t("（已下架的餐點）", "(Removed item)");
        const std::string price = item ? money(item->price * line.quantity) : "-";
        lines.push_back(ui::padRight(name + " ×" + std::to_string(line.quantity), ITEM_NAME_WIDTH) +
                        padLeft(price, PRICE_WIDTH));
    }
    lines.push_back(ui::padRight(ui::paint(ui::t("合計", "Total"), ui::color::BOLD), ITEM_NAME_WIDTH) +
                    padLeft(money(totalPrice(r, store)), PRICE_WIDTH));
    return lines;
}

void showStep(ui::Io& io, const std::string& title, const ui::Block& content) {
    ui::clearScreen(io.out);
    ui::Block body = content;
    body.push_back("");
    body.push_back(ui::paint(ui::t("（直接按 Enter 取消預約）", "(Press Enter to cancel)"), ui::color::GRAY));
    printBlock(io, ui::box(body, BOX_WIDTH, ui::color::LINE, "⏰ " + title));
}

// 新增預約的每一步；任何一步按 Enter 或輸入結束都會取消，不會存任何東西
void doBook(ui::Io& io, ScheduleStore& store, const menu::StoreCatalog& catalog, const Clock& clock,
            const Payer& payer, const common::User& user, std::string& notice) {
    const std::string title = ui::t("新增預約", "New booking");
    const std::string cancelled = ui::t("已取消，沒有新增預約。", "Cancelled. Nothing was booked.");

    // 第 1 步：種類
    const auto& categories = menu::categories();
    ui::Block content = {ui::t("第 1 步：選種類", "Step 1: pick a category"), ""};
    std::string row;
    for (std::size_t i = 0; i < categories.size(); ++i) {
        row += ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY) + " " + categories[i], 12);
        if (i % 4 == 3) {
            content.push_back(row);
            row.clear();
        }
    }
    if (!row.empty()) {
        content.push_back(row);
    }
    showStep(io, title, content);
    const auto category = askNumber(io, ui::t("種類號碼 > ", "Category > "), 1, static_cast<int>(categories.size()));
    if (category.kind != Reply::Number) {
        notice = cancelled;
        return;
    }
    const auto stores = catalog.storesIn(categories[static_cast<std::size_t>(category.value - 1)]);
    if (stores.empty()) {
        notice = ui::t("這個種類目前沒有店家。", "No stores in this category.");
        return;
    }

    // 第 2 步：店家
    content = {ui::t("第 2 步：選店家", "Step 2: pick a store"), ""};
    for (std::size_t i = 0; i < stores.size(); ++i) {
        content.push_back(ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY), 3) + stores[i]->name +
                          ui::paint("  " + stores[i]->area, ui::color::GRAY));
    }
    showStep(io, title, content);
    const auto storeChoice = askNumber(io, ui::t("店家號碼 > ", "Store > "), 1, static_cast<int>(stores.size()));
    if (storeChoice.kind != Reply::Number) {
        notice = cancelled;
        return;
    }
    const common::Store& shop = *stores[static_cast<std::size_t>(storeChoice.value - 1)];
    if (shop.items.empty()) {
        notice = ui::t("這家店還沒有上架任何餐點。", "This store has no items yet.");
        return;
    }

    // 第 3 步：餐點和數量，可以選好幾種
    Reservation draft{0, user.studentId, Minutes{}, shop.id, {}};
    std::string message;
    while (true) {
        content = {ui::t("第 3 步：選餐點（可以選好幾種）", "Step 3: pick items (as many as you like)"), ""};
        for (std::size_t i = 0; i < shop.items.size(); ++i) {
            const auto& item = shop.items[i];
            const std::string text = ui::padRight(item.name, ITEM_NAME_WIDTH) + padLeft(money(item.price), PRICE_WIDTH);
            content.push_back(ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY), 3) +
                              (item.stock == 0 ? ui::paint(text + ui::t("  售完", "  Sold out"), ui::color::GRAY) : text));
        }
        if (!draft.lines.empty()) {
            content.push_back("");
            content.push_back(ui::paint(ui::t("已選：", "Selected:"), ui::color::BOLD));
            for (const auto& line : orderLines(draft, &shop)) {
                content.push_back("   " + line);
            }
        }
        if (!message.empty()) {
            content.push_back("");
            content.push_back(ui::paint(message, ui::color::RED));
            message.clear();
        }
        showStep(io, title, content);
        const std::string prompt = draft.lines.empty()
                                       ? ui::t("餐點號碼 > ", "Item > ")
                                       : ui::t("再加餐點號碼（選好了直接按 Enter）> ", "Add another item (Enter when done) > ");
        const auto pick = askNumber(io, prompt, 1, static_cast<int>(shop.items.size()));
        if (pick.kind == Reply::End || (pick.kind == Reply::Empty && draft.lines.empty())) {
            notice = cancelled;
            return;
        }
        if (pick.kind == Reply::Empty) {
            break;  // 選好了
        }
        const common::MenuItem& item = shop.items[static_cast<std::size_t>(pick.value - 1)];
        if (item.stock == 0) {
            message = ui::t("「" + item.name + "」售完了，請選別的。", item.name + " is sold out.");
            continue;
        }
        auto existing = std::find_if(draft.lines.begin(), draft.lines.end(),
                                     [&item](const Line& l) { return l.itemId == item.id; });
        if (existing == draft.lines.end() && draft.lines.size() >= MAX_LINES) {
            message = ui::t("一筆預約最多 " + std::to_string(MAX_LINES) + " 種餐點。",
                            "At most " + std::to_string(MAX_LINES) + " different items.");
            continue;
        }
        const int already = existing == draft.lines.end() ? 0 : existing->quantity;
        if (already >= MAX_QUANTITY) {
            message = ui::t("同一道餐點最多 " + std::to_string(MAX_QUANTITY) + " 份。",
                            "At most " + std::to_string(MAX_QUANTITY) + " of the same item.");
            continue;
        }
        const auto quantity = askNumber(io, ui::t("「" + item.name + "」要幾份（1～", item.name + " quantity (1-") +
                                                std::to_string(MAX_QUANTITY - already) + ui::t("）> ", ") > "),
                                        1, MAX_QUANTITY - already);
        if (quantity.kind == Reply::End) {
            notice = cancelled;
            return;
        }
        if (quantity.kind == Reply::Empty) {
            continue;  // 不加這道，回到選餐點
        }
        if (existing == draft.lines.end()) {
            draft.lines.push_back({item.id, quantity.value});
        } else {
            existing->quantity += quantity.value;
        }
    }

    // 第 4 步：日期
    const auto today = std::chrono::floor<std::chrono::days>(clock());
    content = {ui::t("第 4 步：選日期", "Step 4: pick a day"), ""};
    for (int i = 0; i < DAYS_TO_CHOOSE; ++i) {
        std::string label = dateLabel(today + std::chrono::days{i});
        if (i == 0) {
            label += ui::t(" 今天", " today");
        } else if (i == 1) {
            label += ui::t(" 明天", " tomorrow");
        }
        content.push_back(ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY), 3) + label);
    }
    showStep(io, title, content);
    const auto dayChoice = askNumber(io, ui::t("日期號碼 > ", "Day > "), 1, DAYS_TO_CHOOSE);
    if (dayChoice.kind != Reply::Number) {
        notice = cancelled;
        return;
    }
    const auto day = today + std::chrono::days{dayChoice.value - 1};

    // 第 5 步：時間
    io.out << ui::paint(ui::t("第 5 步：取餐時間，例如 12:30（至少 ", "Step 5: pick-up time, e.g. 12:30 (at least ") +
                            std::to_string(MIN_LEAD_MINUTES) + ui::t(" 分鐘後）", " minutes from now)"),
                        ui::color::BOLD)
           << '\n';
    while (true) {
        const auto line = ui::readLine(io, ui::t("時間 > ", "Time > "));
        if (!line || line->find_first_not_of(' ') == std::string::npos) {
            notice = cancelled;
            return;
        }
        const auto clockTime = parseClock(*line);
        if (!clockTime) {
            printError(io, ui::t("時間格式是「時:分」，例如 12:30 或 9:05。", "Use hours:minutes, e.g. 12:30 or 9:05."));
            continue;
        }
        draft.time = day + std::chrono::minutes{*clockTime};
        if (const std::string error = checkTime(draft.time, clock()); !error.empty()) {
            printError(io, error);
            continue;
        }
        break;
    }

    // 第 6 步：確認，接著用信用卡付款；付款成功才算預約成功
    const int amount = totalPrice(draft, &shop);
    content = {ui::t("請確認預約內容", "Please confirm"), "",
               ui::paint(ui::t("店家  ", "Store  "), ui::color::GRAY) + shop.name,
               ui::paint(ui::t("時間  ", "Time   "), ui::color::GRAY) + shortTime(draft.time), ""};
    for (const auto& line : orderLines(draft, &shop)) {
        content.push_back(line);
    }
    content.push_back("");
    content.push_back(ui::paint(ui::t("確認後要先用信用卡付款 ", "You'll pay ") + money(amount) +
                                    ui::t("，付款成功才算預約完成", " by credit card to complete the booking"),
                                ui::color::BOLD));
    showStep(io, title, content);
    const auto confirm =
        askNumber(io, ui::t("輸入 1 確認並付款 > ", "Enter 1 to confirm and pay > "), 1, 1);
    if (confirm.kind != Reply::Number) {
        notice = cancelled;
        return;
    }

    // 第 7 步：付款
    std::string payNotice;
    if (!payer(io, user.studentId, amount, payNotice)) {
        // 付款失敗的原因用紅字，下一行說明沒有新增預約（notice 用 '\n' 分行顯示）
        notice = ui::paint(payNotice.empty() ? ui::t("沒有完成付款。", "Payment was not completed.") : payNotice,
                           ui::color::RED) +
                 "\n" + ui::t("沒有新增預約。", "Nothing was booked.");
        return;
    }
    draft.paid = amount;
    store.add(draft);
    notice = ui::t("已用信用卡付款 ", "Paid ") + money(amount) + ui::t("，預約成功！", " by card. Booked!") + "\n" +
             shortTime(draft.time) + " " + shop.name;
}

// 一筆預約的詳細內容，可以取消
void showDetail(ui::Io& io, ScheduleStore& store, const menu::StoreCatalog& catalog, const Clock& clock, int id,
                std::string& notice) {
    const Reservation* r = store.find(id);
    if (r == nullptr) {
        return;
    }
    const common::Store* shop = catalog.findStore(r->storeId);
    const bool due = r->time <= clock();
    ui::Block content = {
        ui::paint(ui::t("店家  ", "Store  "), ui::color::GRAY) + (shop ? shop->name : ui::t("（店家已下架）", "(Store removed)")),
        ui::paint(ui::t("時間  ", "Time   "), ui::color::GRAY) + shortTime(r->time) + "  " +
            (due ? ui::paint(ui::t("⏰ 到時間了", "⏰ Due"), ui::color::RED) : ui::paint(ui::t("等待中", "Waiting"), ui::color::GREEN)),
        "",
    };
    for (const auto& line : orderLines(*r, shop)) {
        content.push_back(line);
    }
    if (r->paid > 0) {
        content.push_back(ui::paint(ui::t("已用信用卡付款 ", "Paid by card ") + money(r->paid), ui::color::GREEN));
    }
    content.push_back("");
    content.push_back(ui::paint("1", ui::color::KEY) + " " +
                      (r->paid > 0 ? ui::t("取消這筆預約（退款 ", "Cancel this booking (refund ") + money(r->paid) + ui::t("）", ")")
                                   : ui::t("取消這筆預約", "Cancel this booking")));
    content.push_back(ui::paint(ui::t("直接按 Enter 返回", "Press Enter to go back"), ui::color::GRAY));
    ui::clearScreen(io.out);
    printBlock(io, ui::box(content, BOX_WIDTH, ui::color::LINE, "⏰ " + ui::t("預約內容", "Booking")));
    if (askNumber(io, "> ", 1, 1).kind != Reply::Number) {
        return;
    }
    if (askNumber(io, ui::t("確定要取消嗎？輸入 1 確定，直接按 Enter 不取消 > ", "Sure? Enter 1 to cancel the booking > "), 1, 1)
            .kind != Reply::Number) {
        return;
    }
    const int refund = r->paid;  // remove 之後 r 就失效了，先記下來
    store.remove(id);
    notice = ui::t("已取消預約。", "Booking cancelled.");
    if (refund > 0) {
        notice += "\n" + money(refund) + ui::t(" 已退回信用卡（本機模擬）。", " refunded to your card (offline simulation).");
    }
}

ui::Block renderSchedule(ui::Hotkeys& keys, ScheduleStore& store, const menu::StoreCatalog& catalog, const Clock& clock,
                         const Payer& payer, std::string& notice) {
    ui::Block content;
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        content.push_back(ui::t("預約訂餐要先登入，才知道是誰的預約。", "Please log in first to book a meal."));
        content.push_back("");
        content.push_back(keys.add(ui::opener(ui::Feature::Register)) + " 👤 " + ui::t("登入／註冊", "Log in / Sign up"));
        return ui::box(content, BOX_WIDTH, ui::color::LINE, "⏰ " + ui::t("預約訂餐", "Schedule"));
    }
    if (!notice.empty()) {
        // notice 可能有好幾行（用 '\n' 分開），一行一行放，才不會超出框線
        std::size_t start = 0;
        while (start <= notice.size()) {
            const std::size_t end = std::min(notice.find('\n', start), notice.size());
            content.push_back(ui::paint(notice.substr(start, end - start), ui::color::GREEN));
            start = end + 1;
        }
        content.push_back("");
        notice.clear();
    }
    // 先複製一份 user：登入的人在其他畫面可能換掉，按鈕裡不能一直參考它
    const common::User me = *user;
    content.push_back(keys.add([&store, &catalog, clock, &payer, me, &notice](ui::Io& io) {
        doBook(io, store, catalog, clock, payer, me, notice);
    }) + " ➕ " + ui::t("新增預約", "New booking"));
    content.push_back("");
    content.push_back(ui::paint(ui::t("我的預約", "My bookings"), ui::color::BOLD));
    const auto mine = store.of(me.studentId);
    if (mine.empty()) {
        content.push_back(ui::paint(ui::t("還沒有預約", "No bookings yet"), ui::color::GRAY));
    }
    const Minutes now = clock();
    for (const Reservation* r : mine) {
        const common::Store* shop = catalog.findStore(r->storeId);
        const int id = r->id;
        const std::string key = keys.add([&store, &catalog, clock, id, &notice](ui::Io& io) {
            showDetail(io, store, catalog, clock, id, notice);
        });
        const std::string status = r->time <= now ? ui::paint(ui::t("⏰ 到時間了", "⏰ Due"), ui::color::RED)
                                                  : ui::paint(ui::t("等待中", "Waiting"), ui::color::GRAY);
        content.push_back(ui::padRight(key, 3) + shortTime(r->time) + "  " +
                          ui::padRight(ui::fit(shop ? shop->name : ui::t("（已下架）", "(Removed)"), STORE_NAME_WIDTH),
                                       STORE_NAME_WIDTH) +
                          padLeft(money(r->paid > 0 ? r->paid : totalPrice(*r, shop)), 6) + "  " + status);
    }
    content.push_back("");
    content.push_back(ui::paint(ui::t("時間到了首頁 🔔 會提醒。預約目前不會自動送出訂單。", "The 🔔 on the home screen reminds you when it's time."),
                                ui::color::GRAY));
    return ui::box(content, BOX_WIDTH, ui::color::LINE, "⏰ " + ui::t("預約訂餐", "Schedule"));
}

}  // namespace

ScheduleStore& reservations() {
    static ScheduleStore data;
    return data;
}

bool payByCard(ui::Io& io, const std::string& studentId, int amount, std::string& notice) {
    const std::optional<int> cardId = payment::chooseCard(io, studentId, notice);
    if (!cardId) {
        if (notice.empty()) {
            notice = ui::t("已取消付款。", "Payment cancelled.");
        }
        return false;
    }
    const payment::PaymentResult result = payment::completePayment(
        payment::cardStore(), studentId, payment::PaymentMethod::CreditCard, cardId, amount);
    if (!result.succeeded()) {
        notice = payment::paymentErrorMessage(result.error);
        return false;
    }
    return true;
}

void runSchedule(ui::Io& io, ScheduleStore& store, const menu::StoreCatalog& catalog, const Clock& clock,
                 const Payer& payer) {
    std::string notice;
    ui::runScreen(io, [&](ui::Hotkeys& keys) { return renderSchedule(keys, store, catalog, clock, payer, notice); });
}

void registerScheduleFeature(const std::filesystem::path& path) {
    reservations().load(path);
    ui::registerFeature(ui::Feature::ScheduledOrder,
                        [](ui::Io& io) { runSchedule(io, reservations(), menu::catalog(), nowTaipei); });
}

}  // namespace schedule
