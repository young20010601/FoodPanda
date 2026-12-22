#include "complaint/screen.h"

#include <algorithm>
#include <optional>
#include <ostream>
#include <utility>
#include <vector>

#include "account/account.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "menu/screen.h"
#include "ui/features.h"

namespace complaint {

namespace {

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }
std::size_t innerWidth() { return boxWidth() - 4; }  // 框線和左右各 1 格空白
constexpr std::size_t LABEL_WIDTH = 6;              // 「店家  」
constexpr std::size_t SHOW_ORDERS = 10;             // 新增客訴時最多列出最近幾筆訂單
constexpr std::size_t CATEGORIES_PER_ROW = 4;

// 列表裡的店名欄：一行扣掉其他欄位（號碼 3、時間 11、空白 4、金額 8、「  已客訴」8（客訴列表的狀態也放得下）），剩下的都給店名，金額靠右對齊成一欄
std::size_t storeNameWidth() { return innerWidth() - 34; }

// 左邊補空白到 width 寬（靠右對齊）
std::string padLeft(const std::string& text, std::size_t width) {
    return std::string(width - std::min(width, ui::displayWidth(text)), ' ') + text;
}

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

// 一直問到輸入符合 isValidText 的文字為止；直接按 Enter 或輸入結束回傳 nullopt（取消）
std::optional<std::string> askText(ui::Io& io, const std::string& prompt) {
    while (true) {
        const auto line = ui::readLine(io, prompt);
        if (!line || line->find_first_not_of(' ') == std::string::npos) {
            return std::nullopt;
        }
        if (isValidText(*line)) {
            return line;
        }
        printError(io, ui::t("最多約 100 個中文字（300 個英文字），不可含「|」，請再輸入一次。",
                             "Up to 300 letters (about 100 CJK), no '|'. Please try again."));
    }
}

std::string money(int amount) { return "$" + std::to_string(amount); }

// "2026-12-08 12:05" → "12-08 12:05"（畫面上不用年份）
std::string shortTime(schedule::Minutes time) { return schedule::formatTime(time).substr(5); }

std::string storeName(const menu::StoreCatalog& catalog, int storeId) {
    const common::Store* store = catalog.findStore(storeId);
    return store ? store->name : ui::t("（店家已下架）", "(Store removed)");
}

const char* statusColor(Status status) {
    switch (status) {
        case Status::Pending: return ui::color::YELLOW;
        case Status::Accepted: return ui::color::GREEN;
        case Status::Rejected: return ui::color::RED;
    }
    return ui::color::GRAY;
}

std::string label(const std::string& zh, const std::string& en) {
    return ui::paint(ui::padRight(ui::t(zh, en), LABEL_WIDTH), ui::color::GRAY);
}

// 標籤後面接一段可能很長的文字，超過寬度就換行並對齊標籤後面
void addWrapped(ui::Block& content, const std::string& head, const std::string& text) {
    const auto lines = wrapText(text, innerWidth() - LABEL_WIDTH);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        content.push_back((i == 0 ? head : std::string(LABEL_WIDTH, ' ')) + lines[i]);
    }
}

// 客訴內容，確認頁和詳細頁共用
void addComplaintLines(ui::Block& content, const menu::StoreCatalog& catalog, const Complaint& c) {
    content.push_back(label("店家", "Store") + storeName(catalog, c.storeId));
    if (c.orderId > 0) {
        content.push_back(label("訂單", "Order") + ui::t("店家訂單 #", "Store order #") + std::to_string(c.orderId));
    }
    content.push_back(label("問題", "Type") + categoryName(c.category));
    content.push_back(label("退款", "Refund") + (c.refund > 0 ? money(c.refund) : ui::t("不申請", "None")));
    addWrapped(content, label("說明", "Detail"), c.description);
}

void showStep(ui::Io& io, const ui::Block& content) {
    ui::clearScreen(io.out);
    ui::Block body = content;
    body.push_back("");
    body.push_back(ui::paint(ui::t("（直接按 Enter 取消客訴）", "(Press Enter to cancel)"), ui::color::GRAY));
    printBlock(io, ui::box(body, boxWidth(), ui::color::LINE, "📢 " + ui::t("新增客訴", "New complaint")));
}

OrderSource& orderSource() {
    static OrderSource source;
    return source;
}

std::string stepTitle(int step, const std::string& zh, const std::string& en) {
    return ui::t("第 " + std::to_string(step) + " 步：" + zh, "Step " + std::to_string(step) + ": " + en);
}

// 沒有接訂單時：選種類 → 選店家，填好 draft.storeId；取消回傳 false
bool pickStore(ui::Io& io, const menu::StoreCatalog& catalog, Complaint& draft, std::string& notice,
               const std::string& cancelled) {
    const auto& storeCategories = menu::categories();
    ui::Block content = {stepTitle(1, "要客訴哪一種店？", "pick the store's category"), ""};
    std::string row;
    for (std::size_t i = 0; i < storeCategories.size(); ++i) {
        row += ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY) + " " + storeCategories[i],
                            innerWidth() / CATEGORIES_PER_ROW);
        if (i % CATEGORIES_PER_ROW == CATEGORIES_PER_ROW - 1) {
            content.push_back(row);
            row.clear();
        }
    }
    if (!row.empty()) {
        content.push_back(row);
    }
    showStep(io, content);
    const auto category =
        askNumber(io, ui::t("種類號碼 > ", "Category > "), 1, static_cast<int>(storeCategories.size()));
    if (category.kind != Reply::Number) {
        notice = cancelled;
        return false;
    }
    const auto stores = catalog.storesIn(storeCategories[static_cast<std::size_t>(category.value - 1)]);
    if (stores.empty()) {
        notice = ui::t("這個種類目前沒有店家。", "No stores in this category.");
        return false;
    }

    content = {stepTitle(2, "選店家", "pick the store"), ""};
    for (std::size_t i = 0; i < stores.size(); ++i) {
        content.push_back(ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY), 3) + stores[i]->name +
                          ui::paint("  " + stores[i]->area, ui::color::GRAY));
    }
    showStep(io, content);
    const auto storeChoice = askNumber(io, ui::t("店家號碼 > ", "Store > "), 1, static_cast<int>(stores.size()));
    if (storeChoice.kind != Reply::Number) {
        notice = cancelled;
        return false;
    }
    draft.storeId = stores[static_cast<std::size_t>(storeChoice.value - 1)]->id;
    return true;
}

// 有接訂單時：從最近的訂單選一筆，填好 draft.orderId、storeId 和退款上限；取消或沒有訂單回傳 false
bool pickOrder(ui::Io& io, const ComplaintStore& store, Complaint& draft, int& maxRefund, std::string& notice,
               const std::string& cancelled) {
    std::vector<OrderChoice> orders;
    for (const auto& o : orderSource()(draft.studentId)) {
        if (o.orderId > 0 && o.storeId > 0 && o.total >= 0 && o.refundLimit >= 0 && orders.size() < SHOW_ORDERS) {
            orders.push_back(o);  // 訂單模組給錯的資料直接略過，不讓它進到客訴
        }
    }
    if (orders.empty()) {
        notice = ui::t("還沒有訂單，下單後才能客訴。", "No orders yet. You can complain after ordering.");
        return false;
    }
    ui::Block content = {stepTitle(1, "要客訴哪一筆訂單？", "which order?"), ""};
    for (std::size_t i = 0; i < orders.size(); ++i) {
        const OrderChoice& o = orders[i];
        std::string text = (o.time.size() > 5 ? o.time.substr(5) : o.time) + "  " +
                           ui::padRight(ui::fit(o.storeName, storeNameWidth()), storeNameWidth()) + "  " +
                           padLeft(money(o.total), 8);
        if (store.ofOrder(o.orderId)) {
            text = ui::paint(text + ui::t("  已客訴", "  Filed"), ui::color::GRAY);
        }
        content.push_back(ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY), 3) + text);
        content.push_back("   " + ui::paint(ui::fit(o.items, innerWidth() - 3), ui::color::GRAY));
    }
    showStep(io, content);
    while (true) {
        const auto choice = askNumber(io, ui::t("訂單號碼 > ", "Order > "), 1, static_cast<int>(orders.size()));
        if (choice.kind != Reply::Number) {
            notice = cancelled;
            return false;
        }
        const OrderChoice& o = orders[static_cast<std::size_t>(choice.value - 1)];
        if (store.ofOrder(o.orderId)) {
            printError(io, ui::t("這筆訂單已經客訴過了，請到「我的客訴」查看。", "Already filed for this order."));
            continue;
        }
        draft.orderId = o.orderId;
        draft.storeId = o.storeId;
        maxRefund = std::min(o.total, o.refundLimit);
        return true;
    }
}

// 新增客訴的每一步；任何一步按 Enter 或輸入結束都會取消，不會存任何東西
void doComplain(ui::Io& io, ComplaintStore& store, const menu::StoreCatalog& catalog, const schedule::Clock& clock,
                const common::User& user, std::string& notice) {
    const std::string cancelled = ui::t("已取消，沒有送出客訴。", "Cancelled. Nothing was sent.");
    Complaint draft;
    draft.studentId = user.studentId;
    int maxRefund = MAX_REFUND;
    const bool picked = orderSource() ? pickOrder(io, store, draft, maxRefund, notice, cancelled)
                                      : pickStore(io, catalog, draft, notice, cancelled);
    if (!picked) {
        return;
    }
    int step = orderSource() ? 2 : 3;

    // 客訴類別
    const auto& types = categories();
    ui::Block content = {stepTitle(step++, "遇到什麼問題？", "what went wrong?"), ""};
    for (std::size_t i = 0; i < types.size(); ++i) {
        content.push_back(ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY), 3) + categoryName(types[i]));
    }
    showStep(io, content);
    const auto typeChoice = askNumber(io, ui::t("問題號碼 > ", "Problem > "), 1, static_cast<int>(types.size()));
    if (typeChoice.kind != Reply::Number) {
        notice = cancelled;
        return;
    }
    draft.category = types[static_cast<std::size_t>(typeChoice.value - 1)];

    // 說明
    content = {stepTitle(step++, "說明發生了什麼事", "describe what happened"), "",
               ui::paint(ui::t("例如：雞腿便當少了一顆滷蛋", "e.g. My bento was missing the egg"), ui::color::GRAY)};
    showStep(io, content);
    const auto description = askText(io, ui::t("說明 > ", "Details > "));
    if (!description) {
        notice = cancelled;
        return;
    }
    draft.description = *description;

    // 申請退款金額
    content = {stepTitle(step, "要申請退款嗎？", "request a refund?"), "",
               ui::t("輸入申請退款的金額；不需要退款請輸入 0。", "Enter the refund amount, or 0 for no refund."),
               ui::paint(ui::t("最多 ", "Up to ") + money(maxRefund) +
                             (orderSource() ? ui::t("（餐點金額，不含運費、小費）", " (food only, no delivery fee or tip)") : "") +
                             ui::t("，店家同意後才會退款。", ". The store decides whether to refund."),
                         ui::color::GRAY)};
    showStep(io, content);
    const auto refund = askNumber(io, ui::t("退款金額 > ", "Refund > "), 0, maxRefund);
    if (refund.kind != Reply::Number) {
        notice = cancelled;
        return;
    }
    draft.refund = refund.value;

    // 確認
    content = {ui::t("請確認客訴內容", "Please confirm"), ""};
    addComplaintLines(content, catalog, draft);
    showStep(io, content);
    if (askNumber(io, ui::t("輸入 1 送出客訴 > ", "Enter 1 to send > "), 1, 1).kind != Reply::Number) {
        notice = cancelled;
        return;
    }
    draft.time = clock();
    if (store.add(draft) == 0) {
        notice = ui::t("無法寫入客訴資料檔，客訴沒有送出，請稍後再試。", "Couldn't save. The complaint was not sent.");
        return;
    }
    notice = ui::t("客訴已送出，店家處理後可以在這裡看到結果。", "Sent! Check back here for the store's reply.");
}

// 一筆客訴的詳細內容與店家回覆
void showDetail(ui::Io& io, const ComplaintStore& store, const menu::StoreCatalog& catalog, int id) {
    const Complaint* c = store.find(id);
    if (c == nullptr) {
        return;
    }
    ui::Block content;
    content.push_back(label("送出", "Sent") + schedule::formatTime(c->time));
    addComplaintLines(content, catalog, *c);
    content.push_back(label("狀態", "Status") + ui::paint(statusName(c->status, c->refund), statusColor(c->status)));
    content.push_back("");
    content.push_back(ui::paint(ui::t("店家回覆", "Store reply"), ui::color::BOLD));
    if (c->reply.empty()) {
        content.push_back(ui::paint(ui::t("店家還沒回覆", "No reply yet"), ui::color::GRAY));
    }
    for (const auto& line : wrapText(c->reply, innerWidth())) {
        content.push_back(line);
    }
    ui::clearScreen(io.out);
    printBlock(io, ui::box(content, boxWidth(), ui::color::LINE, "📢 " + ui::t("客訴內容", "Complaint")));
    ui::readLine(io, ui::t("按 Enter 返回 > ", "Press Enter to go back > "));
}

ui::Block renderComplaint(ui::Hotkeys& keys, ComplaintStore& store, const menu::StoreCatalog& catalog,
                          const schedule::Clock& clock, std::string& notice) {
    ui::Block content;
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        content.push_back(ui::t("客訴要先登入，店家才知道是誰的問題。", "Please log in first to file a complaint."));
        content.push_back("");
        content.push_back(keys.add(ui::opener(ui::Feature::Register)) + " 👤 " + ui::t("登入／註冊", "Log in / Sign up"));
        return ui::box(content, boxWidth(), ui::color::LINE, "📢 " + ui::t("客訴", "Complaints"));
    }
    if (!notice.empty()) {
        content.push_back(ui::paint(notice, ui::color::GREEN));
        content.push_back("");
        notice.clear();
    }
    // 先複製一份 user：登入的人在其他畫面可能換掉，按鈕裡不能一直參考它
    const common::User me = *user;
    content.push_back(keys.add([&store, &catalog, clock, me, &notice](ui::Io& io) {
        doComplain(io, store, catalog, clock, me, notice);
    }) + " ➕ " + ui::t("新增客訴", "New complaint"));
    content.push_back("");
    content.push_back(ui::paint(ui::t("我的客訴", "My complaints"), ui::color::BOLD));
    const auto mine = store.of(me.studentId);
    if (mine.empty()) {
        content.push_back(ui::paint(ui::t("還沒有客訴", "No complaints yet"), ui::color::GRAY));
    }
    for (const Complaint* c : mine) {
        const int id = c->id;
        const std::string key = keys.add([&store, &catalog, id](ui::Io& io) { showDetail(io, store, catalog, id); });
        content.push_back(ui::padRight(key, 3) + shortTime(c->time) + "  " +
                          ui::padRight(ui::fit(storeName(catalog, c->storeId), storeNameWidth()), storeNameWidth()) +
                          "  " + ui::paint(statusName(c->status, c->refund), statusColor(c->status)));
    }
    return ui::box(content, boxWidth(), ui::color::LINE, "📢 " + ui::t("客訴", "Complaints"));
}

// UTF-8 一個字元佔幾個位元組（看第一個位元組）
std::size_t charBytes(unsigned char lead) {
    if (lead >= 0xF0) {
        return 4;
    }
    if (lead >= 0xE0) {
        return 3;
    }
    if (lead >= 0xC0) {
        return 2;
    }
    return 1;
}

}  // namespace

std::vector<std::string> wrapText(const std::string& text, std::size_t width) {
    std::vector<std::string> lines;
    std::string line;
    std::size_t lineWidth = 0;
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t n = std::min(charBytes(static_cast<unsigned char>(text[i])), text.size() - i);
        const std::string ch = text.substr(i, n);
        const std::size_t w = ui::displayWidth(ch);
        if (lineWidth + w > width && !line.empty()) {
            lines.push_back(line);
            line.clear();
            lineWidth = 0;
        }
        line += ch;
        lineWidth += w;
        i += n;
    }
    if (!line.empty()) {
        lines.push_back(line);
    }
    return lines;
}

void setOrderSource(OrderSource source) { orderSource() = std::move(source); }

void runComplaint(ui::Io& io, ComplaintStore& store, const menu::StoreCatalog& catalog, const schedule::Clock& clock) {
    std::string notice;
    ui::runScreen(io, [&](ui::Hotkeys& keys) { return renderComplaint(keys, store, catalog, clock, notice); });
}

void registerComplaintFeature(const std::filesystem::path& path) {
    {
        const auto lock = common::FileLock::acquire(path);  // 另一個視窗正在存檔時，等它存完再讀
        complaints().load(path);
    }
    // 畫首頁前、直接按 Enter 重新整理時重新讀客訴（店家剛處理的結果也看得到）
    ui::addDataRefresher([] { complaints().reload(); });
    ui::registerFeature(ui::Feature::Complaint, [](ui::Io& io) {
        complaints().reload();  // 進入時重新讀檔：店家剛處理的客訴、退款結果看得到
        runComplaint(io, complaints(), menu::catalog(), schedule::nowTaipei);
    });
}

}  // namespace complaint
