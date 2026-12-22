#include "review/screen.h"

#include <algorithm>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

#include "account/account.h"
#include "blacklist/blacklist.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "complaint/screen.h"
#include "customer_orders/customer_orders.h"
#include "menu/screen.h"
#include "ui/features.h"

namespace review {

namespace {

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }
std::size_t innerWidth() { return boxWidth() - 4; }  // 框線和左右各 1 格空白
constexpr std::size_t INDENT = 3;                   // 評論文字往右縮排幾格
constexpr std::size_t SHOW_ORDERS = 10;             // 寫評論時最多列出最近幾筆訂單
constexpr std::size_t CATEGORIES_PER_ROW = 4;
constexpr std::size_t SHOW_REVIEWS = 20;            // 看店家評論時最多列出幾則

// 列表裡的店名欄：一行扣掉其他欄位（號碼 3、時間 11、空白 4、金額 8、「  已評論」10），剩下的都給店名，金額靠右對齊成一欄
std::size_t storeNameWidth() { return innerWidth() - 36; }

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

std::string money(int amount) { return "$" + std::to_string(amount); }

// "2026-12-08 12:05" → "12-08 12:05"（畫面上不用年份）
std::string shortTime(const std::string& time) { return time.size() > 5 ? time.substr(5) : time; }

std::string storeName(const menu::StoreCatalog& catalog, int storeId) {
    const common::Store* store = catalog.findStore(storeId);
    return store ? store->name : ui::t("（店家已下架）", "(Store removed)");
}

// 「4.3 ★ · 12 則評論」；沒有評論時顯示「尚無評論」
std::string summaryText(const Summary& s) {
    if (s.count == 0) {
        return ui::t("尚無評論", "No reviews yet");
    }
    return std::to_string(s.average10 / 10) + "." + std::to_string(s.average10 % 10) + " ★ · " +
           std::to_string(s.count) + ui::t(" 則評論", s.count == 1 ? " review" : " reviews");
}

std::string sortName(SortOrder order) {
    switch (order) {
        case SortOrder::Newest: return ui::t("最新", "Newest");
        case SortOrder::HighestFirst: return ui::t("星等高到低", "Highest");
        case SortOrder::LowestFirst: return ui::t("星等低到高", "Lowest");
    }
    return ui::t("最新", "Newest");
}

void addIndented(ui::Block& content, const std::string& text, const char* color = nullptr) {
    for (const auto& line : complaint::wrapText(text, innerWidth() - INDENT)) {
        content.push_back(std::string(INDENT, ' ') + (color ? ui::paint(line, color) : line));
    }
}

// 一則評論：星等、遮罩暱稱、時間，下面是文字和店家回覆
void addReview(ui::Block& content, const Review& r, const std::string& head) {
    content.push_back(head + ui::paint(starsText(r.stars), ui::color::YELLOW) + "  " +
                      blacklist::maskedNickname(r.nickname) + "  " +
                      ui::paint(shortTime(schedule::formatTime(r.time)), ui::color::GRAY));
    addIndented(content, r.text);
    if (!r.reply.empty()) {
        addIndented(content, ui::t("店家回覆：", "Store reply: ") + r.reply, ui::color::GRAY);
    }
}

// showCancel：第 3 步直接按 Enter 是「只給星等」不是取消，那一步不顯示取消提示
void showStep(ui::Io& io, const ui::Block& content, bool showCancel = true) {
    ui::clearScreen(io.out);
    ui::Block body = content;
    if (showCancel) {
        body.push_back("");
        body.push_back(ui::paint(ui::t("（直接按 Enter 取消）", "(Press Enter to cancel)"), ui::color::GRAY));
    }
    printBlock(io, ui::box(body, boxWidth(), ui::color::LINE, "💬 " + ui::t("寫評論", "Write a review")));
}

// 可以評論的店家訂單：已確認收餐，依訂單由新到舊
struct Reviewable {
    const customer_orders::StoreOrder* order;
    std::string orderedAt;
};

std::vector<Reviewable> reviewableOrders(const customer_orders::OrderStore& orders, const std::string& studentId) {
    std::vector<Reviewable> result;
    for (const customer_orders::OrderRecord* record : orders.of(studentId)) {
        for (const auto& shop : record->stores) {
            if (shop.status == customer_orders::OrderStatus::Completed && result.size() < SHOW_ORDERS) {
                result.push_back({&shop, record->orderedAt});
            }
        }
    }
    return result;
}

// 寫評論：選訂單 → 星等 → 文字 → 確認；按 Enter 或輸入結束都會取消（文字那一步按 Enter 是不寫文字）
void doWrite(ui::Io& io, ReviewStore& store, const customer_orders::OrderStore& orders, const schedule::Clock& clock,
             const common::User& user, std::string& notice) {
    const std::string cancelled = ui::t("已取消，沒有送出評論。", "Cancelled. Nothing was posted.");
    const auto list = reviewableOrders(orders, user.studentId);
    if (list.empty()) {
        notice = ui::t("還沒有可以評論的訂單：到「訂單與記帳」確認收到餐點後就能評論。",
                       "Nothing to review yet. Confirm receipt in Orders first.");
        return;
    }

    // 第 1 步：選訂單
    ui::Block content = {ui::t("第 1 步：要評論哪一筆訂單？", "Step 1: which order?"), ""};
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto& shop = *list[i].order;
        std::string text = shortTime(list[i].orderedAt) + "  " +
                           ui::padRight(ui::fit(shop.storeName, storeNameWidth()), storeNameWidth()) + "  " +
                           padLeft(money(shop.totalPaid), 8);
        if (store.ofOrder(shop.id)) {
            text = ui::paint(text + ui::t("  已評論", "  Reviewed"), ui::color::GRAY);
        }
        content.push_back(ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY), INDENT) + text);
    }
    showStep(io, content);
    const customer_orders::StoreOrder* picked = nullptr;
    while (picked == nullptr) {
        const auto choice = askNumber(io, ui::t("訂單號碼 > ", "Order > "), 1, static_cast<int>(list.size()));
        if (choice.kind != Reply::Number) {
            notice = cancelled;
            return;
        }
        picked = list[static_cast<std::size_t>(choice.value - 1)].order;
        if (store.ofOrder(picked->id)) {
            printError(io, ui::t("這筆訂單已經評論過了。", "You already reviewed this order."));
            picked = nullptr;
        }
    }

    Review draft;
    draft.studentId = user.studentId;
    draft.nickname = user.nickname;
    draft.storeOrderId = picked->id;
    draft.storeId = picked->storeId;

    // 第 2 步：星等
    content = {ui::t("第 2 步：給幾顆星？", "Step 2: how many stars?"), "", picked->storeName, ""};
    for (int s = MAX_STARS; s >= MIN_STARS; --s) {
        content.push_back(ui::padRight(ui::paint(std::to_string(s), ui::color::KEY), INDENT) +
                          ui::paint(starsText(s), ui::color::YELLOW));
    }
    showStep(io, content);
    const auto stars = askNumber(io, ui::t("星等（1～5）> ", "Stars (1-5) > "), MIN_STARS, MAX_STARS);
    if (stars.kind != Reply::Number) {
        notice = cancelled;
        return;
    }
    draft.stars = stars.value;

    // 第 3 步：文字（可以不寫）
    content = {ui::t("第 3 步：想說些什麼？", "Step 3: anything to add?"), "",
               ui::paint(ui::t("直接按 Enter 只給星等，不寫文字。", "Press Enter to skip."), ui::color::GRAY)};
    showStep(io, content, false);
    while (true) {
        const auto line = ui::readLine(io, ui::t("評論 > ", "Review > "));
        if (!line) {
            notice = cancelled;
            return;
        }
        const std::string text = line->find_first_not_of(' ') == std::string::npos ? "" : *line;
        if (isValidText(text, true)) {
            draft.text = text;
            break;
        }
        printError(io, ui::t("最多約 100 個中文字（300 個英文字），不可含「|」，請再輸入一次。",
                             "Up to 300 letters (about 100 CJK), no '|'. Please try again."));
    }

    // 第 4 步：確認
    content = {ui::t("請確認評論內容", "Please confirm"), "", picked->storeName,
               ui::paint(starsText(draft.stars), ui::color::YELLOW)};
    addIndented(content, draft.text.empty() ? ui::t("（只給星等）", "(Stars only)") : draft.text);
    showStep(io, content);
    if (askNumber(io, ui::t("輸入 1 送出評論 > ", "Enter 1 to post > "), 1, 1).kind != Reply::Number) {
        notice = cancelled;
        return;
    }
    draft.time = clock();
    if (store.add(draft) == 0) {
        notice = ui::t("無法寫入評論資料檔，評論沒有送出，請稍後再試。", "Couldn't save. The review was not posted.");
        return;
    }
    notice = ui::t("評論已送出，謝謝你！", "Review posted. Thank you!");
}

// 看某家店的評論，可以切換排序
void showStoreReviews(ui::Io& io, const ReviewStore& store, int shopId) {
    SortOrder order = SortOrder::Newest;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        // 每次重畫都用編號找店名：直接按 Enter 重新讀菜單後，舊的店家資料不能再用
        ui::Block content = {ui::paint(storeName(menu::catalog(), shopId), ui::color::BOLD) + "  " +
                                 summaryText(store.summary(shopId)),
                             ""};
        std::string sortRow = ui::t("排序：", "Sort: ");
        for (const SortOrder option : {SortOrder::Newest, SortOrder::HighestFirst, SortOrder::LowestFirst}) {
            const std::string name = option == order ? ui::paint("[" + sortName(option) + "]", ui::color::BOLD)
                                                      : sortName(option);
            sortRow += keys.add([&order, option](ui::Io&) { order = option; }) + " " + name + "  ";
        }
        content.push_back(sortRow);
        content.push_back("");
        const auto list = store.ofStore(shopId, order);
        if (list.empty()) {
            content.push_back(ui::paint(ui::t("還沒有人評論這家店", "No reviews for this store yet"), ui::color::GRAY));
        }
        for (std::size_t i = 0; i < list.size() && i < SHOW_REVIEWS; ++i) {
            addReview(content, *list[i], "");
        }
        if (list.size() > SHOW_REVIEWS) {
            content.push_back(ui::paint(ui::t("只顯示前 ", "Showing first ") + std::to_string(SHOW_REVIEWS) +
                                            ui::t(" 則", ""),
                                        ui::color::GRAY));
        }
        return ui::box(content, boxWidth(), ui::color::LINE, "💬 " + ui::t("店家評論", "Store reviews"));
    });
}

// 選種類 → 選店家，再看那家店的評論
void doBrowse(ui::Io& io, const ReviewStore& store, const menu::StoreCatalog& catalog) {
    const auto& categories = menu::categories();
    ui::Block content = {ui::t("要看哪一種店？", "Pick a category"), ""};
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
    content.push_back("");
    content.push_back(ui::paint(ui::t("（直接按 Enter 返回）", "(Press Enter to go back)"), ui::color::GRAY));
    ui::clearScreen(io.out);
    printBlock(io, ui::box(content, boxWidth(), ui::color::LINE, "💬 " + ui::t("看店家評論", "Store reviews")));
    const auto category = askNumber(io, ui::t("種類號碼 > ", "Category > "), 1, static_cast<int>(categories.size()));
    if (category.kind != Reply::Number) {
        return;
    }
    const auto stores = catalog.storesIn(categories[static_cast<std::size_t>(category.value - 1)]);
    content = {};
    for (std::size_t i = 0; i < stores.size(); ++i) {
        content.push_back(ui::padRight(ui::paint(std::to_string(i + 1), ui::color::KEY), INDENT) +
                          ui::padRight(stores[i]->name, storeNameWidth()) +
                          ui::paint(summaryText(store.summary(stores[i]->id)), ui::color::GRAY));
    }
    if (stores.empty()) {
        content.push_back(ui::paint(ui::t("這個種類目前沒有店家。", "No stores in this category."), ui::color::GRAY));
    }
    content.push_back("");
    content.push_back(ui::paint(ui::t("（直接按 Enter 返回）", "(Press Enter to go back)"), ui::color::GRAY));
    ui::clearScreen(io.out);
    printBlock(io, ui::box(content, boxWidth(), ui::color::LINE, "💬 " + ui::t("選店家", "Pick a store")));
    if (stores.empty()) {
        ui::readLine(io, ui::t("按 Enter 返回 > ", "Press Enter to go back > "));
        return;
    }
    const auto choice = askNumber(io, ui::t("店家號碼 > ", "Store > "), 1, static_cast<int>(stores.size()));
    if (choice.kind != Reply::Number) {
        return;
    }
    showStoreReviews(io, store, stores[static_cast<std::size_t>(choice.value - 1)]->id);
}

ui::Block renderReviews(ui::Hotkeys& keys, ReviewStore& store, const customer_orders::OrderStore& orders,
                        const menu::StoreCatalog& catalog, const schedule::Clock& clock, std::string& notice) {
    ui::Block content;
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        content.push_back(ui::t("評論要先登入。", "Please log in first."));
        content.push_back("");
        content.push_back(keys.add(ui::opener(ui::Feature::Register)) + " 👤 " + ui::t("登入／註冊", "Log in / Sign up"));
        return ui::box(content, boxWidth(), ui::color::LINE, "💬 " + ui::t("評論", "Reviews"));
    }
    if (!notice.empty()) {
        content.push_back(ui::paint(notice, ui::color::GREEN));
        content.push_back("");
        notice.clear();
    }
    // 先複製一份 user：登入的人在其他畫面可能換掉，按鈕裡不能一直參考它
    const common::User me = *user;
    content.push_back(keys.add([&store, &orders, clock, me, &notice](ui::Io& io) {
        doWrite(io, store, orders, clock, me, notice);
    }) + " ✍️ " + ui::t("寫評論", "Write a review"));
    content.push_back(keys.add([&store, &catalog](ui::Io& io) { doBrowse(io, store, catalog); }) + " 🔍 " +
                      ui::t("看店家評論", "Browse store reviews"));
    content.push_back("");
    content.push_back(ui::paint(ui::t("我的評論", "My reviews"), ui::color::BOLD));
    const auto mine = store.of(me.studentId);
    if (mine.empty()) {
        content.push_back(ui::paint(ui::t("還沒有寫過評論", "No reviews yet"), ui::color::GRAY));
    }
    for (const Review* r : mine) {
        content.push_back(ui::paint(storeName(catalog, r->storeId), ui::color::BOLD));
        addReview(content, *r, "   ");
    }
    return ui::box(content, boxWidth(), ui::color::LINE, "💬 " + ui::t("評論", "Reviews"));
}

}  // namespace

void runReviews(ui::Io& io, ReviewStore& store, const customer_orders::OrderStore& orders,
                const menu::StoreCatalog& catalog, const schedule::Clock& clock) {
    std::string notice;
    ui::runScreen(io, [&](ui::Hotkeys& keys) { return renderReviews(keys, store, orders, catalog, clock, notice); });
}

void registerReviewFeature(const std::filesystem::path& path) {
    {
        const auto lock = common::FileLock::acquire(path);  // 另一個視窗正在存檔時，等它存完再讀
        reviews().load(path);
    }
    // 畫首頁前、直接按 Enter 重新整理時重新讀評論（店家剛回覆的也看得到）
    ui::addDataRefresher([] { reviews().refresh(); });
    ui::registerFeature(ui::Feature::Reviews, [](ui::Io& io) {
        // 進入時重新讀檔：店家剛回覆的評論、剛確認完成的訂單都看得到
        reviews().refresh();
        std::string refreshError;
        customer_orders::orders().refresh(refreshError);
        runReviews(io, reviews(), customer_orders::orders(), menu::catalog(), schedule::nowTaipei);
    });
}

}  // namespace review
