#include "schedule/screen.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

#include "account/account.h"
#include "cart/cart.h"
#include "cart/screen.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "menu/screen.h"
#include "order_notes/order_notes.h"
#include "order_notes/screen.h"
#include "payment/payment.h"
#include "payment/screen.h"
#include "pickup/pickup.h"
#include "ranking/ranking.h"
#include "ui/features.h"

namespace schedule {

namespace {

constexpr std::size_t PRICE_WIDTH = 7;
constexpr std::size_t CATEGORIES_PER_ROW = 4;
// 預約列表一行除了店名以外的寬度：號碼 3、時間 16（「12/07（一）16:00」）、空白 2、金額 6、空白 2、
// 狀態（「⏰ 到時間了」11，留 12）
constexpr std::size_t LIST_OTHER_WIDTH = 3 + 16 + 2 + 6 + 2 + 12;

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }
std::size_t innerWidth() { return boxWidth() - 4; }  // 框線和左右各 1 格空白

// 預約列表裡的店名欄：扣掉其他欄位，剩下的都給店名
std::size_t storeNameWidth() { return innerWidth() - LIST_OTHER_WIDTH; }

// 售完標示，沒售完的餐點也留這一欄，價格才會對齊同一欄
std::string soldOutLabel() { return ui::t("  售完", "  Sold out"); }

// 選餐點那一步的餐點名稱欄：扣掉號碼 3 格、價格、售完欄，價格靠右
std::size_t itemNameWidth() { return innerWidth() - 3 - PRICE_WIDTH - ui::displayWidth(soldOutLabel()); }

// 預約內容（已選的餐點、合計）的名稱欄：價格靠框的右邊；indent 是這幾行前面縮排的格數
std::size_t lineNameWidth(std::size_t indent) { return innerWidth() - indent - PRICE_WIDTH; }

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

// 預約內容：每種餐點一行，最後是金額。
// 已付款的預約用付款時記下的名稱和單價，再列出優惠、運費和實付；沒付款的舊預約查目前菜單，只列合計。
// indent 是這幾行前面縮排的格數（金額靠框的右邊）
ui::Block orderLines(const Reservation& r, const common::Store* store, std::size_t indent = 0) {
    ui::Block lines;
    const auto row = [&lines, indent](const std::string& label, const std::string& amount) {
        lines.push_back(ui::padRight(label, lineNameWidth(indent)) + padLeft(amount, PRICE_WIDTH));
    };
    for (const auto& line : r.lines) {
        if (r.paid > 0) {
            row(line.name + " ×" + std::to_string(line.quantity), money(line.unitPrice * line.quantity));
            continue;
        }
        const common::MenuItem* item = findItem(store, line.itemId);
        row((item ? item->name : ui::t("（已下架的餐點）", "(Removed item)")) + " ×" + std::to_string(line.quantity),
            item ? money(item->price * line.quantity) : "-");
    }
    if (r.paid == 0) {
        row(ui::paint(ui::t("合計", "Total"), ui::color::BOLD), money(totalPrice(r, store)));
        return lines;
    }
    row(ui::t("餐點小計", "Items"), money(r.itemSubtotal));
    if (r.itemDiscount > 0) {
        row(ui::t("優惠", "Discount"), "-" + money(r.itemDiscount));
    }
    row(r.deliveryPayable < r.deliveryFee
            ? ui::t("運費（原 ", "Delivery (was ") + money(r.deliveryFee) + ui::t("，免運）", ", free)")
            : ui::t("運費", "Delivery"),
        money(r.deliveryPayable));
    if (r.tip > 0) {
        row(ui::t("小費", "Tip"), money(r.tip));
    }
    row(ui::paint(ui::t("實付", "Paid"), ui::color::BOLD), money(r.paid));
    return lines;
}

// 用購物車結帳的同一套規則（運費、滿額免運、合作店 9 折，只套用最划算的一種）算這筆預約要付多少，
// 把付款明細和每道餐點的名稱、單價記進 draft。成功回傳空字串，promotion 是套用的優惠名稱（沒有是空字串）
std::string priceDraft(Reservation& draft, const common::Store& shop, std::string& promotion) {
    std::vector<cart::CartLine> cartLines;
    for (auto& line : draft.lines) {
        const common::MenuItem* item = findItem(&shop, line.itemId);
        if (item == nullptr) {
            return ui::t("有餐點剛被下架，請重新預約。", "An item was just removed. Please book again.");
        }
        line.unitPrice = item->price;
        line.name = item->name;
        cartLines.push_back({shop.id, shop.name, item->id, item->name, item->price, line.quantity, 0});
    }
    const cart::PricingResult pricing = cart::findBestPrice(cartLines, cart::checkoutDeliveryCharges(cartLines),
                                                            cart::checkoutPromotions(cartLines));
    if (!pricing.quote || pricing.quote->stores.size() != 1) {
        return cart::checkoutPricingError(pricing.error);
    }
    const cart::CheckoutQuote& quote = *pricing.quote;
    draft.storeName = shop.name;
    draft.itemSubtotal = quote.itemSubtotal;
    draft.deliveryFee = quote.stores.front().deliveryFee;
    draft.deliveryPayable = quote.stores.front().deliveryPayable;
    draft.itemDiscount = quote.itemDiscount;
    draft.paid = quote.amountDue;
    promotion = quote.totalDiscount > 0 ? quote.promotionName : "";
    if (draft.paid != draft.itemSubtotal - draft.itemDiscount + draft.deliveryPayable) {
        draft.paid = 0;
        return ui::t("無法計算預約金額。", "Unable to calculate the booking amount.");
    }
    return "";
}

// showCancel：第 3 步選餐點時直接按 Enter 是「選好了」，那一步不顯示取消提示
void showStep(ui::Io& io, const std::string& title, const ui::Block& content, bool showCancel = true) {
    ui::clearScreen(io.out);
    ui::Block body = content;
    if (showCancel) {
        body.push_back("");
        body.push_back(ui::paint(ui::t("（直接按 Enter 取消預約）", "(Press Enter to cancel)"), ui::color::GRAY));
    }
    printBlock(io, ui::box(body, boxWidth(), ui::color::LINE, "⏰ " + title));
}

// 新增預約的每一步；任何一步按 Enter 或輸入結束都會取消，不會存任何東西
void doBook(ui::Io& io, ScheduleStore& store, menu::StoreCatalog& catalog, const Clock& clock,
            const Payer& payer, const common::User& user, std::string& notice) {
    const std::string title = ui::t("新增預約", "New booking");
    const std::string cancelled = ui::t("已取消，沒有新增預約。", "Cancelled. Nothing was booked.");

    // 第 1 步：種類
    const auto& categories = menu::categories();
    ui::Block content = {ui::t("第 1 步：選種類", "Step 1: pick a category"), ""};
    std::string row;
    for (std::size_t i = 0; i < categories.size(); ++i) {
        row += ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY) + " " + categories[i],
                            innerWidth() / CATEGORIES_PER_ROW);
        if (i % CATEGORIES_PER_ROW == CATEGORIES_PER_ROW - 1) {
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
            const std::string text = ui::padRight(item.name, itemNameWidth()) + padLeft(money(item.price), PRICE_WIDTH);
            content.push_back(ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY), 3) +
                              (item.stock == 0 ? ui::paint(text + soldOutLabel(), ui::color::GRAY) : text));
        }
        if (!draft.lines.empty()) {
            content.push_back("");
            content.push_back(ui::paint(ui::t("已選：", "Selected:"), ui::color::BOLD));
            for (const auto& line : orderLines(draft, &shop, 3)) {
                content.push_back("   " + line);
            }
        }
        if (!message.empty()) {
            content.push_back("");
            content.push_back(ui::paint(message, ui::color::RED));
            message.clear();
        }
        showStep(io, title, content, false);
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
        // 限量餐點最多只能訂到目前剩下的份數（付款時會扣庫存）
        const int limit = item.stock > 0 ? std::min(MAX_QUANTITY, item.stock) : MAX_QUANTITY;
        if (already >= limit) {
            message = ui::t("「" + item.name + "」最多 " + std::to_string(limit) + " 份。",
                            "At most " + std::to_string(limit) + " of " + item.name + ".");
            continue;
        }
        const auto quantity = askNumber(io, ui::t("「" + item.name + "」要幾份（1～", item.name + " quantity (1-") +
                                                std::to_string(limit - already) + ui::t("）> ", ") > "),
                                        1, limit - already);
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

    // 第 6 步：確認，接著用信用卡付款；付款成功才算預約成功。
    // 金額跟購物車結帳一樣：餐點小計 + 運費，套用最划算的一種優惠（滿額免運、合作店 9 折）
    std::string promotion;
    if (const std::string error = priceDraft(draft, shop, promotion); !error.empty()) {
        notice = ui::paint(error, ui::color::RED) + "\n" + ui::t("沒有新增預約。", "Nothing was booked.");
        return;
    }
    content = {ui::t("請確認預約內容", "Please confirm"), "",
               ui::paint(ui::t("店家  ", "Store  "), ui::color::GRAY) + shop.name,
               ui::paint(ui::t("時間  ", "Time   "), ui::color::GRAY) + shortTime(draft.time), ""};
    for (const auto& line : orderLines(draft, &shop)) {
        content.push_back(line);
    }
    if (!promotion.empty()) {
        content.push_back(ui::paint(ui::t("已套用：", "Applied: ") + promotion, ui::color::GREEN));
    }
    content.push_back("");
    content.push_back(ui::paint(ui::t("確認後選擇小費，再用信用卡付款 ", "Then choose a tip and pay ") + money(draft.paid) +
                                    ui::t("＋小費", " + tip by card"),
                                ui::color::BOLD));
    content.push_back(ui::paint(ui::t("付款成功才算預約完成，時間到了會自動送出訂單",
                                      "Booked once paid; sent automatically at that time"),
                                ui::color::GRAY));
    showStep(io, title, content);
    const auto confirm =
        askNumber(io, ui::t("輸入 1 確認並付款 > ", "Enter 1 to confirm and pay > "), 1, 1);
    if (confirm.kind != Reply::Number) {
        notice = cancelled;
        return;
    }

    // 第 7 步：給店家的備註（order_notes::askNote 會檢查字數和禁止字元，不合規定請顧客重打）。
    // 這一步直接按 Enter 是「不寫備註」，不是取消；輸入結束（EOF）才取消。
    // 備註先存在預約裡，時間到了送出成訂單時才存進 order_notes（那時才有逐店訂單編號）
    ui::clearScreen(io.out);
    printBlock(io, ui::box({ui::t("第 7 步：要給店家的備註嗎？", "Step 7: a note for the store?"), "",
                            ui::t("例如「不要香菜」「放一樓警衛室」，最多 ", "e.g. \"No cilantro\", up to ") +
                                std::to_string(order_notes::MAX_CHARS) + ui::t(" 個字", " characters"),
                            ui::paint(ui::t("（直接按 Enter 表示不寫備註）", "(Press Enter for no note)"),
                                      ui::color::GRAY)},
                           boxWidth(), ui::color::LINE, "⏰ " + title));
    const std::optional<std::string> note = order_notes::askNote(io, ui::t("備註 > ", "Note > "));
    if (!note) {
        notice = cancelled;
        return;
    }
    draft.note = *note;

    // 第 8 步：小費（跟購物車結帳一樣用 payment::chooseTip，輸入 0 表示不給）。
    // 先清畫面、獨立一步顯示，提示和錯誤訊息不會跟上一步的確認提示擠在同一行
    ui::clearScreen(io.out);
    printBlock(io, ui::box({ui::t("第 8 步：要給外送員小費嗎？", "Step 8: add a tip?"), "",
                            ui::t("預約金額 ", "Booking total ") + money(draft.paid) +
                                ui::t("，加上小費後用信用卡付款", "; the tip is added before paying by card")},
                           boxWidth(), ui::color::LINE, "⏰ " + title));
    const std::optional<int> tip = payment::chooseTip(io, draft.paid);
    if (!tip) {
        notice = cancelled;
        return;
    }
    draft.tip = *tip;
    draft.paid += *tip;
    // 付款前檢查月餐費上限（跟個人結帳同一個函式），超過時讓顧客決定要不要繼續
    if (!cart::confirmMonthlyBudget(io, user.studentId, draft.paid)) {
        notice = cancelled;
        return;
    }

    // 第 9 步：付款。付款前先扣庫存，付款失敗再加回去（另一個視窗可能剛把餐點買完）
    std::vector<std::pair<int, int>> stockItems;
    for (const Line& line : draft.lines) {
        stockItems.emplace_back(line.itemId, line.quantity);
    }
    const menu::EditResult stockResult = catalog.takeStock(stockItems);
    if (stockResult != menu::EditResult::Ok) {
        notice = ui::paint(menu::editMessage(stockResult), ui::color::RED) + "\n" +
                 ui::t("沒有新增預約。", "Nothing was booked.");
        return;
    }
    std::string payNotice;
    if (!payer(io, user.studentId, draft.paid, payNotice)) {
        for (auto& item : stockItems) {
            item.second = -item.second;
        }
        catalog.takeStock(stockItems);
        // 付款失敗的原因用紅字，下一行說明沒有新增預約（notice 用 '\n' 分行顯示）
        notice = ui::paint(payNotice.empty() ? ui::t("沒有完成付款。", "Payment was not completed.") : payNotice,
                           ui::color::RED) +
                 "\n" + ui::t("沒有新增預約。", "Nothing was booked.");
        return;
    }
    store.add(draft);
    notice = ui::t("已用信用卡付款 ", "Paid ") + money(draft.paid) + ui::t("，預約成功！", " by card. Booked!") + "\n" +
             shortTime(draft.time) + " " + shop.name;
}

// 一筆預約的詳細內容，可以取消
void showDetail(ui::Io& io, ScheduleStore& store, menu::StoreCatalog& catalog, const Clock& clock, int id,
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
    // 備註最長 50 個中文字（100 欄），切成好幾行才不會撐破框
    const ui::Block noteLines = order_notes::wrapNote(r->note, innerWidth() - 7);
    for (std::size_t i = 0; i < noteLines.size(); ++i) {
        content.push_back((i == 0 ? ui::paint(ui::t("備註   ", "Note   "), ui::color::GRAY) : std::string(7, ' ')) +
                          noteLines[i]);
    }
    content.push_back("");
    content.push_back(ui::paint("1", ui::color::KEY) + " " +
                      (r->paid > 0 ? ui::t("取消這筆預約（退款 ", "Cancel this booking (refund ") + money(r->paid) + ui::t("）", ")")
                                   : ui::t("取消這筆預約", "Cancel this booking")));
    content.push_back(ui::paint(ui::t("直接按 Enter 返回", "Press Enter to go back"), ui::color::GRAY));
    ui::clearScreen(io.out);
    printBlock(io, ui::box(content, boxWidth(), ui::color::LINE, "⏰ " + ui::t("預約內容", "Booking")));
    if (askNumber(io, "> ", 1, 1).kind != Reply::Number) {
        return;
    }
    if (askNumber(io, ui::t("確定要取消嗎？輸入 1 確定，直接按 Enter 不取消 > ", "Sure? Enter 1 to cancel the booking > "), 1, 1)
            .kind != Reply::Number) {
        return;
    }
    const int refund = r->paid;  // remove 之後 r 就失效了，先記下來
    std::vector<std::pair<int, int>> stockItems;  // 取消後把付款時扣的庫存加回去
    for (const Line& line : r->lines) {
        stockItems.emplace_back(line.itemId, -line.quantity);
    }
    if (!store.remove(id)) {
        notice = ui::t("這筆預約已經送出或不存在，無法取消。", "This booking was already submitted or no longer exists.");
        return;
    }
    notice = ui::t("已取消預約。", "Booking cancelled.");
    if (refund > 0) {  // 付款功能上線前的舊預約沒付款、也沒扣庫存
        catalog.takeStock(stockItems);
        notice += "\n" + money(refund) + ui::t(" 已退回信用卡（本機模擬）。", " refunded to your card (offline simulation).");
    }
}

ui::Block renderSchedule(ui::Hotkeys& keys, ScheduleStore& store, menu::StoreCatalog& catalog, const Clock& clock,
                         const Payer& payer, std::string& notice) {
    ui::Block content;
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        content.push_back(ui::t("預約訂餐要先登入，才知道是誰的預約。", "Please log in first to book a meal."));
        content.push_back("");
        content.push_back(keys.add(ui::opener(ui::Feature::Register)) + " 👤 " + ui::t("登入／註冊", "Log in / Sign up"));
        return ui::box(content, boxWidth(), ui::color::LINE, "⏰ " + ui::t("預約訂餐", "Schedule"));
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
                          ui::padRight(ui::fit(shop ? shop->name : ui::t("（已下架）", "(Removed)"), storeNameWidth()),
                                       storeNameWidth()) +
                          padLeft(money(r->paid > 0 ? r->paid : totalPrice(*r, shop)), 6) + "  " + status);
    }
    content.push_back("");
    content.push_back(ui::paint(ui::t("時間到了會自動送出訂單，到「訂單與記帳」查看。", "At the booked time the order is sent; see Orders."),
                                ui::color::GRAY));
    return ui::box(content, boxWidth(), ui::color::LINE, "⏰ " + ui::t("預約訂餐", "Schedule"));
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

void runSchedule(ui::Io& io, ScheduleStore& store, menu::StoreCatalog& catalog, const Clock& clock,
                 const Payer& payer) {
    std::string notice;
    ui::runScreen(io, [&](ui::Hotkeys& keys) { return renderSchedule(keys, store, catalog, clock, payer, notice); });
}

std::optional<customer_orders::OrderRecord> toOrder(const Reservation& r) {
    if (r.paid <= 0 || r.lines.empty()) {
        return std::nullopt;  // 沒付款的舊預約沒有付款明細，不能當成已付款的訂單
    }
    customer_orders::StoreOrder storeOrder;
    storeOrder.storeId = r.storeId;
    storeOrder.storeName = r.storeName;
    for (const auto& line : r.lines) {
        storeOrder.items.push_back({line.itemId, line.name, line.unitPrice, line.quantity});
    }
    storeOrder.itemSubtotal = r.itemSubtotal;
    storeOrder.deliveryFee = r.deliveryFee;
    storeOrder.deliveryPayable = r.deliveryPayable;
    storeOrder.itemDiscount = r.itemDiscount;
    storeOrder.tip = r.tip;
    storeOrder.totalPaid = r.paid;

    customer_orders::OrderRecord order;
    order.studentId = r.studentId;
    order.orderedAt = formatTime(r.time);  // 訂單時間是預約的時間（記帳算在那一天）
    order.paymentMethod = payment::PaymentMethod::CreditCard;
    order.itemSubtotal = r.itemSubtotal;
    order.deliveryFee = r.deliveryFee;
    order.itemDiscount = r.itemDiscount;
    order.deliveryDiscount = r.deliveryFee - r.deliveryPayable;
    order.tip = r.tip;
    order.totalPaid = r.paid;
    order.stores.push_back(std::move(storeOrder));
    return order;
}

bool submitAsOrder(const Reservation& r, std::string& error) {
    std::optional<customer_orders::OrderRecord> order = toOrder(r);
    if (!order) {
        error = ui::t("這筆預約沒有付款明細。", "This booking has no payment record.");
        return false;
    }
    const std::optional<int> orderId = customer_orders::orders().add(std::move(*order), error);
    if (!orderId) {
        return false;
    }
    // 訂單已經存好；備註、排行榜和通知失敗不影響訂單，不重送（重送會變成兩筆訂單）
    // 備註要用逐店訂單編號存（add 回傳的是交易編號），預約只有一家店
    bool noteSaved = true;
    if (!r.note.empty()) {
        const customer_orders::OrderRecord* saved = customer_orders::orders().find(*orderId);
        std::string noteError;
        noteSaved = saved != nullptr && !saved->stores.empty() &&
                    order_notes::save(saved->stores.front().id, r.note, noteError);
    }
    if (const auto user = account::findUser(account::DEFAULT_PATH, r.studentId)) {
        ranking::recordOrder(*user);
    }
    pickup::notify(r.studentId, r.storeName,
                   noteSaved ? ui::t("預約的訂單已送出，到「訂單與記帳」查看", "Your booked order was sent. See Orders.")
                             : ui::t("預約的訂單已送出，但備註沒有存到，到「訂單與記帳」查看",
                                     "Your booked order was sent, but the note was not saved. See Orders."));
    return true;
}

int submitDue(ScheduleStore& store, Minutes now, const Submitter& submit) {
    // 整段在預約檔的鎖內做：另一個程式同時啟動時，等這邊送完才讀到「已經沒有這筆預約」，不會重複下單
    return store.takeDuePaid(now, [&submit](const Reservation& r) {
        std::string error;
        return submit(r, error);
    });
}

int submitDueReservations() {
    return submitDue(reservations(), nowTaipei(), submitAsOrder);
}

void registerScheduleFeature(const std::filesystem::path& path) {
    {
        const auto lock = common::FileLock::acquire(path);  // 另一個視窗正在存檔時，等它存完再讀
        reservations().load(path);
    }
    // 畫首頁前、直接按 Enter 重新整理時重新讀預約（另一個視窗剛新增或取消的也看得到）
    ui::addDataRefresher([] { reservations().refresh(); });
    ui::registerFeature(ui::Feature::ScheduledOrder, [](ui::Io& io) {
        submitDueReservations();  // 打開預約畫面前，先把到時間的送出（裡面會重新讀檔）
        runSchedule(io, reservations(), menu::catalog(), nowTaipei);
    });
}

}  // namespace schedule
