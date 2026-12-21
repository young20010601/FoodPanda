#include "review_reply/screen.h"

#include <algorithm>
#include <string>
#include <vector>

#include "complaint/screen.h"
#include "menu/screen.h"
#include "pickup/pickup.h"
#include "store_account/screen.h"
#include "ui/app.h"
#include "ui/features.h"

namespace review_reply {

namespace {

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }
std::size_t innerWidth() { return boxWidth() - 4; }  // 框線和左右各 1 格空白
constexpr std::size_t INDENT = 3;                   // 評論文字往右縮排幾格

void printBlock(ui::Io& io, const ui::Block& block) {
    for (const auto& line : block) {
        io.out << line << '\n';
    }
}

void addIndented(ui::Block& content, const std::string& text, const char* color = nullptr) {
    for (const auto& line : complaint::wrapText(text, innerWidth() - INDENT)) {
        content.push_back(std::string(INDENT, ' ') + (color ? ui::paint(line, color) : line));
    }
}

// 一則評論：head（號碼）、星等、暱稱、時間，下面是文字和回覆狀態。店家畫面不顯示學號
void addReview(ui::Block& content, const review::Review& r, const std::string& head) {
    content.push_back(head + ui::paint(review::starsText(r.stars), ui::color::YELLOW) + "  " + r.nickname + "  " +
                      ui::paint(schedule::formatTime(r.time), ui::color::GRAY));
    if (r.text.empty()) {
        addIndented(content, ui::t("（只給星等）", "(Stars only)"), ui::color::GRAY);
    } else {
        addIndented(content, r.text);
    }
    if (r.reply.empty()) {
        addIndented(content, ui::t("未回覆", "Not replied"), ui::color::RED);
    } else {
        addIndented(content, ui::t("店家回覆：", "Your reply: ") + r.reply, ui::color::GREEN);
    }
}

// 「4.3 ★ · 12 則評論 · 2 則待回覆」；沒有評論時顯示「尚無評論」
std::string summaryText(const review::ReviewStore& store, int storeId) {
    const review::Summary s = store.summary(storeId);
    if (s.count == 0) {
        return ui::t("尚無評論", "No reviews yet");
    }
    return std::to_string(s.average10 / 10) + "." + std::to_string(s.average10 % 10) + " ★ · " +
           std::to_string(s.count) + ui::t(" 則評論 · ", " reviews · ") + std::to_string(pendingCount(store, storeId)) +
           ui::t(" 則待回覆", " to reply");
}

// 列表最上面的結果訊息；失敗用紅色，才不會被誤認成已經回覆
struct Notice {
    std::string text;
    const char* color = ui::color::GREEN;
};

// 通知顧客店家回覆了評論：前台 🔔 會跳數字。通知只是提醒，送不出去也不影響已經存好的回覆
void notifyCustomer(const std::string& studentId, int storeId, bool edited) {
    const common::Store* shop = menu::catalog().findStore(storeId);
    pickup::notify(studentId, shop ? shop->name : "店家",
                   edited ? "店家修改了評論回覆，請到「評論」查看" : "店家回覆了您的評論，請到「評論」查看");
}

// 顯示這則評論，讀回覆直到合法或取消；回傳要顯示在列表上的訊息
Notice doReply(ui::Io& io, review::ReviewStore& store, int reviewId) {
    const review::Review* r = store.find(reviewId);
    if (r == nullptr) {
        return {ui::t("找不到這則評論。", "Review not found."), ui::color::RED};
    }
    ui::Block content;
    addReview(content, *r, "");
    content.push_back("");
    content.push_back(ui::paint(ui::t("回覆最多約 100 個中文字，不可含 | 或換行；輸入 0 取消",
                                      "Up to 300 bytes, no '|' or line breaks; 0 to cancel"),
                                ui::color::GRAY));
    const std::string title = r->reply.empty() ? ui::t("回覆評論", "Reply") : ui::t("修改回覆", "Edit reply");
    ui::clearScreen(io.out);
    printBlock(io, ui::box(content, boxWidth(), ui::color::LINE, "⭐ " + title));
    // reply 會重新讀檔，r 可能失效：通知要用的資料先複製一份
    const std::string studentId = r->studentId;
    const int storeId = r->storeId;
    const std::string oldReply = r->reply;
    while (true) {
        const auto text = ui::readLine(io, ui::t("回覆 > ", "Reply > "));
        if (!text || *text == "0") {
            return {ui::t("已取消回覆。", "Reply cancelled.")};
        }
        if (!review::isValidText(*text, false)) {
            io.out << ui::paint(ui::t("回覆不可空白、不可含 | 或控制字元，且最多 300 位元組，請重新輸入。",
                                      "Reply must be visible text without '|', at most 300 bytes. Try again."),
                                ui::color::RED)
                   << '\n';
            continue;
        }
        if (!store.reply(reviewId, *text)) {
            return {ui::t("回覆存檔失敗，請稍後再試。", "Could not save the reply. Please try again."), ui::color::RED};
        }
        if (*text != oldReply) {  // 送出一模一樣的回覆就不再通知一次
            notifyCustomer(studentId, storeId, !oldReply.empty());
        }
        return {ui::t("已回覆，顧客在前台馬上看得到。", "Reply posted. Customers can see it now.")};
    }
}

ui::Block renderList(ui::Hotkeys& keys, review::ReviewStore& store, int storeId, std::size_t& page,
                     Notice& notice) {
    const auto list = store.ofStore(storeId, review::SortOrder::Newest);
    const std::size_t pages = std::max<std::size_t>(1, (list.size() + PAGE_SIZE - 1) / PAGE_SIZE);
    page = std::min(page, pages - 1);

    ui::Block content = {ui::paint(summaryText(store, storeId), ui::color::BOLD), ""};
    if (!notice.text.empty()) {
        content.push_back(ui::paint(notice.text, notice.color));
        content.push_back("");
    }
    if (list.empty()) {
        content.push_back(ui::paint(ui::t("還沒有顧客評論你的店。", "No reviews for your store yet."), ui::color::GRAY));
    }
    for (std::size_t i = page * PAGE_SIZE; i < list.size() && i < (page + 1) * PAGE_SIZE; ++i) {
        const int id = list[i]->id;
        addReview(content, *list[i], keys.add([&store, &notice, id](ui::Io& io) { notice = doReply(io, store, id); }) + " ");
    }
    if (pages > 1) {
        std::string row;
        if (page > 0) {
            row += keys.add([&page, &notice](ui::Io&) { --page; notice = {}; }) + ui::t(" 上一頁  ", " Prev  ");
        }
        if (page + 1 < pages) {
            row += keys.add([&page, &notice](ui::Io&) { ++page; notice = {}; }) + ui::t(" 下一頁  ", " Next  ");
        }
        row += ui::paint(ui::t("第 ", "Page ") + std::to_string(page + 1) + " / " + std::to_string(pages) +
                             ui::t(" 頁", ""),
                         ui::color::GRAY);
        content.push_back("");
        content.push_back(row);
    }
    content.push_back("");
    content.push_back(ui::paint(ui::t("輸入評論號碼回覆（已回覆的可以修改）", "Pick a review to reply or edit"),
                                ui::color::GRAY));
    return ui::box(content, boxWidth(), ui::color::LINE, "⭐ " + ui::t("回覆評論", "Reply reviews"));
}

}  // namespace

int pendingCount(const review::ReviewStore& store, int storeId) {
    const auto list = store.ofStore(storeId);
    return static_cast<int>(std::count_if(list.begin(), list.end(), [](const review::Review* r) { return r->reply.empty(); }));
}

void runReviewReply(ui::Io& io, review::ReviewStore& store, std::optional<int> storeId) {
    if (!storeId) {
        ui::clearScreen(io.out);
        io.out << ui::paint(ui::t("請先登入店家帳號。", "Please log in as a store first."), ui::color::RED) << '\n';
        ui::waitEnter(io);
        return;
    }
    std::size_t page = 0;
    Notice notice;
    const int id = *storeId;
    ui::runScreen(io, [&](ui::Hotkeys& keys) { return renderList(keys, store, id, page, notice); });
}

void registerReviewReplyFeature() {
    ui::registerFeature(ui::Feature::ReplyReviews, [](ui::Io& io) {
        review::reviews().refresh();  // 進入時重新讀檔：顧客視窗剛寫的評論也列得出來
        runReviewReply(io, review::reviews(), store_account::currentStoreId());
    });
    ui::setRatingCounter([] {
        // 後台首頁每次重畫都重新讀檔，評分和待回覆數跟著顧客視窗更新（下面的待回覆數接著用同一份資料）
        review::reviews().refresh();
        const auto id = store_account::currentStoreId();
        return id ? review::reviews().summary(*id).average10 : 0;
    });
    ui::setPendingReviewCounter([] {
        const auto id = store_account::currentStoreId();
        return id ? pendingCount(review::reviews(), *id) : 0;
    });
}

}  // namespace review_reply
