#include "complaint_review/screen.h"

#include <algorithm>
#include <string>
#include <vector>

#include "account/account.h"
#include "common/input.h"
#include "complaint/screen.h"
#include "menu/screen.h"
#include "pickup/pickup.h"
#include "store_account/screen.h"
#include "ui/app.h"
#include "ui/features.h"

namespace complaint_review {

namespace {

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }
std::size_t innerWidth() { return boxWidth() - 4; }  // 框線和左右各 1 格空白
constexpr std::size_t INDENT = 3;                   // 客訴文字往右縮排幾格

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

// 店家畫面只顯示暱稱，不顯示學號
std::string nicknameOf(const std::string& studentId) {
    const auto user = account::findUser(account::DEFAULT_PATH, studentId);
    return user ? user->nickname : ui::t("顧客", "Customer");
}

std::string refundText(int refund) {
    return refund > 0 ? ui::t("申請退款 $", "Refund $") + std::to_string(refund) : ui::t("不申請退款", "No refund");
}

const char* statusColor(complaint::Status status) {
    return status == complaint::Status::Pending ? ui::color::RED : ui::color::GREEN;
}

// 一筆客訴的摘要：head（號碼）、類別、狀態、暱稱、時間、退款
void addSummary(ui::Block& content, const complaint::Complaint& c, const std::string& head) {
    content.push_back(head + ui::paint(complaint::categoryName(c.category), ui::color::BOLD) + "  " +
                      ui::paint(complaint::statusName(c.status, c.refund), statusColor(c.status)));
    addIndented(content, nicknameOf(c.studentId) + "  " + schedule::formatTime(c.time) + "  " + refundText(c.refund),
                ui::color::GRAY);
}

// 通知顧客處理結果：前台 🔔 會跳數字。通知只是提醒，送不出去也不影響已經處理好的客訴
void notifyCustomer(const std::string& studentId, int storeId, complaint::Status status, int refund) {
    const common::Store* shop = menu::catalog().findStore(storeId);
    std::string result = "客訴已處理";
    if (status == complaint::Status::Rejected) {
        result = "客訴已駁回";
    } else if (refund > 0) {
        result = "客訴已同意退款 $" + std::to_string(refund);
    }
    pickup::notify(studentId, shop ? shop->name : "店家", result + "，請到「客訴」看店家回覆");
}

struct Notice {
    std::string text;
    const char* color = ui::color::GREEN;
};

// 讀一個 0～max 的選項；EOF 回傳 0（當作取消）
int readChoice(ui::Io& io, const std::string& prompt, int max) {
    while (true) {
        const auto line = ui::readLine(io, prompt);
        if (!line) {
            return 0;
        }
        const auto n = common::parseInt(*line);
        if (n && *n >= 0 && *n <= max) {
            return *n;
        }
        io.out << ui::paint(ui::t("請輸入 0～", "Enter 0-") + std::to_string(max) + ui::t("。", "."), ui::color::RED)
               << '\n';
    }
}

// 顯示客訴內容；待處理的讓店家同意或駁回、寫回覆、確認後存檔。回傳要顯示在列表上的訊息
Notice doReview(ui::Io& io, complaint::ComplaintStore& store, int complaintId) {
    const complaint::Complaint* c = store.find(complaintId);
    if (c == nullptr) {
        return {ui::t("找不到這筆客訴。", "Complaint not found."), ui::color::RED};
    }
    ui::Block content;
    addSummary(content, *c, "");
    if (c->orderId > 0) {
        addIndented(content, ui::t("店家訂單 #", "Store order #") + std::to_string(c->orderId), ui::color::GRAY);
    }
    content.push_back("");
    addIndented(content, c->description);
    if (!c->reply.empty()) {
        content.push_back("");
        addIndented(content, ui::t("店家回覆：", "Your reply: ") + c->reply, ui::color::GREEN);
    }
    const bool pending = c->status == complaint::Status::Pending;
    const std::string acceptText = c->refund > 0 ? ui::t("同意退款 $", "Approve refund $") + std::to_string(c->refund)
                                                 : ui::t("已處理", "Mark handled");
    if (pending) {
        content.push_back("");
        content.push_back("1 " + acceptText + "   2 " + ui::t("駁回", "Reject") + "   0 " + ui::t("返回", "Back"));
    }
    ui::clearScreen(io.out);
    printBlock(io, ui::box(content, boxWidth(), ui::color::LINE, "💵 " + ui::t("客訴內容", "Complaint")));
    if (!pending) {
        ui::waitEnter(io);  // 處理過不能再改，只能看
        return {};
    }

    const int choice = readChoice(io, "> ", 2);
    if (choice == 0) {
        return {};
    }
    const complaint::Status status = choice == 1 ? complaint::Status::Accepted : complaint::Status::Rejected;
    io.out << ui::paint(ui::t("回覆最多約 100 個中文字，不可含 | 或換行；輸入 0 取消",
                              "Up to 300 bytes, no '|' or line breaks; 0 to cancel"),
                        ui::color::GRAY)
           << '\n';
    std::string reply;
    while (true) {
        const auto text = ui::readLine(io, ui::t("回覆 > ", "Reply > "));
        if (!text || *text == "0") {
            return {ui::t("已取消，客訴仍待處理。", "Cancelled. Still pending.")};
        }
        if (complaint::isValidText(*text)) {
            reply = *text;
            break;
        }
        io.out << ui::paint(ui::t("回覆不可空白、不可含 | 或控制字元，且最多 300 位元組，請重新輸入。",
                                  "Reply must be visible text without '|', at most 300 bytes. Try again."),
                            ui::color::RED)
               << '\n';
    }
    const std::string decision = choice == 1 ? acceptText : ui::t("駁回", "Reject");
    io.out << ui::t("確認「", "Confirm \"") << decision << ui::t("」？處理後不能修改。", "\"? This cannot be changed.")
           << '\n';
    if (readChoice(io, ui::t("1 確認  0 取消 > ", "1 Confirm  0 Cancel > "), 1) != 1) {
        return {ui::t("已取消，客訴仍待處理。", "Cancelled. Still pending.")};
    }
    // resolve 會重新讀檔，c 可能失效：通知要用的資料先複製一份
    const std::string studentId = c->studentId;
    const int storeId = c->storeId;
    const int refund = c->refund;
    if (!store.resolve(complaintId, status, reply)) {
        // 另一個程式可能已經處理過，或存不進資料檔
        return {ui::t("處理失敗：可能已被處理或存檔失敗，請重新查看。", "Failed: already handled or could not save."),
                ui::color::RED};
    }
    notifyCustomer(studentId, storeId, status, refund);
    return {ui::t("已處理，顧客在前台「我的客訴」馬上看得到。", "Done. The customer can see it now.")};
}

ui::Block renderList(ui::Hotkeys& keys, complaint::ComplaintStore& store, int storeId, std::size_t& page,
                     Notice& notice) {
    // 每次重畫都重新查，resolve 重新讀檔後舊指標會失效
    const auto list = store.ofStore(storeId);
    const std::size_t pages = std::max<std::size_t>(1, (list.size() + PAGE_SIZE - 1) / PAGE_SIZE);
    page = std::min(page, pages - 1);

    ui::Block content = {ui::paint(std::to_string(store.pendingCount(storeId)) + ui::t(" 件待處理", " pending") +
                                       " · " + ui::t("共 ", "") + std::to_string(list.size()) +
                                       ui::t(" 件", " total"),
                                   ui::color::BOLD),
                         ""};
    if (!notice.text.empty()) {
        content.push_back(ui::paint(notice.text, notice.color));
        content.push_back("");
    }
    if (list.empty()) {
        content.push_back(ui::paint(ui::t("還沒有顧客客訴你的店。", "No complaints for your store."), ui::color::GRAY));
    }
    for (std::size_t i = page * PAGE_SIZE; i < list.size() && i < (page + 1) * PAGE_SIZE; ++i) {
        const int id = list[i]->id;
        addSummary(content, *list[i],
                   keys.add([&store, &notice, id](ui::Io& io) { notice = doReview(io, store, id); }) + " ");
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
    content.push_back(ui::paint(ui::t("輸入客訴號碼查看與處理", "Pick a complaint to view or handle"), ui::color::GRAY));
    return ui::box(content, boxWidth(), ui::color::LINE, "💵 " + ui::t("客訴退款", "Refunds"));
}

}  // namespace

void runComplaintReview(ui::Io& io, complaint::ComplaintStore& store, std::optional<int> storeId) {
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

void registerComplaintReviewFeature() {
    ui::registerFeature(ui::Feature::RefundReview, [](ui::Io& io) {
        complaint::complaints().reload();  // 看得到前台程式剛送出的客訴
        runComplaintReview(io, complaint::complaints(), store_account::currentStoreId());
    });
    ui::setPendingRefundCounter([] {
        complaint::complaints().reload();  // 後台首頁每次重畫都重新讀檔，顧客剛送出的客訴按 Enter 就算進去
        const auto id = store_account::currentStoreId();
        return id ? complaint::complaints().pendingCount(*id) : 0;
    });
}

}  // namespace complaint_review
