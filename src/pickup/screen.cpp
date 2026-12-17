#include "pickup/screen.h"

#include <algorithm>
#include <cstddef>
#include <ostream>
#include <string>

#include "account/account.h"
#include "common/safe_file.h"
#include "menu/screen.h"
#include "ui/app.h"
#include "ui/features.h"

namespace pickup {

namespace {

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }
std::size_t innerWidth() { return boxWidth() - 4; }  // 框線和左右各 1 格空白
constexpr std::size_t BADGE_WIDTH = 5;              // 「[新] 」
constexpr std::size_t TIME_WIDTH = 13;              // 「12-08 12:05  」
constexpr std::size_t PRICE_WIDTH = 8;

// 左邊補空白到 width 寬（靠右對齊）
std::string padLeft(const std::string& text, std::size_t width) {
    return std::string(width - std::min(width, ui::displayWidth(text)), ' ') + text;
}

// "2026-12-08 12:05" → "12-08 12:05"（畫面上不用年份）
std::string shortTime(schedule::Minutes time) { return schedule::formatTime(time).substr(5); }

std::string money(int amount) { return "$" + std::to_string(amount); }

void printBlock(ui::Io& io, const ui::Block& block) {
    for (const auto& line : block) {
        io.out << line << '\n';
    }
}

void addDueReservations(ui::Block& content, const std::string& studentId, const schedule::ScheduleStore& reservations,
                        const menu::StoreCatalog& catalog, schedule::Minutes now) {
    content.push_back(ui::paint("⏰ " + ui::t("預約時間到了", "Scheduled orders due"), ui::color::BOLD));
    int count = 0;
    for (const schedule::Reservation* r : reservations.of(studentId)) {
        if (r->time > now) {
            break;  // of() 依時間由早到晚，後面都還沒到
        }
        const common::Store* store = catalog.findStore(r->storeId);
        const std::string name = store ? store->name : ui::t("（店家已不存在）", "(store removed)");
        const std::size_t nameWidth = innerWidth() - BADGE_WIDTH - TIME_WIDTH - PRICE_WIDTH;
        content.push_back(std::string(BADGE_WIDTH, ' ') + ui::padRight(shortTime(r->time), TIME_WIDTH) +
                          ui::padRight(ui::fit(name, nameWidth), nameWidth) +
                          // 金額靠右，對齊框的右邊
                          ui::paint(padLeft(money(schedule::totalPrice(*r, store)), PRICE_WIDTH), ui::color::GREEN));
        ++count;
    }
    if (count == 0) {
        content.push_back(ui::paint("     " + ui::t("沒有到時間的預約", "Nothing due"), ui::color::GRAY));
    } else {
        content.push_back(ui::paint("     " + ui::t("到「⏰ 預約訂餐」查看明細或取消。", "See ⏰ Schedule for details."),
                                    ui::color::GRAY));
    }
}

void addNotices(ui::Block& content, const std::string& studentId, const NoticeStore& store) {
    content.push_back(ui::paint("🥡 " + ui::t("取餐通知", "Pickup notices"), ui::color::BOLD));
    const auto mine = store.of(studentId);
    if (mine.empty()) {
        content.push_back(ui::paint("     " + ui::t("還沒有取餐通知", "No notices yet"), ui::color::GRAY));
        return;
    }
    const std::size_t textWidth = innerWidth() - BADGE_WIDTH - TIME_WIDTH;
    for (std::size_t i = 0; i < mine.size() && i < SHOW_NOTICES; ++i) {
        const Notice& n = *mine[i];
        const std::string badge = n.read ? std::string(BADGE_WIDTH, ' ')
                                         : ui::paint(ui::t("[新]", "[!] "), ui::color::RED) + " ";
        content.push_back(badge + ui::padRight(shortTime(n.time), TIME_WIDTH) +
                          ui::fit(n.storeName + ui::t("：", ": ") + n.message, textWidth));
    }
}

}  // namespace

int bellCount(const std::string& studentId, const NoticeStore& store, const schedule::ScheduleStore& reservations,
              schedule::Minutes now) {
    return store.unreadCount(studentId) + reservations.dueCount(studentId, now);
}

void runPickup(ui::Io& io, NoticeStore& store, const schedule::ScheduleStore& reservations,
               const menu::StoreCatalog& catalog, const schedule::Clock& clock) {
    ui::Block content;
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        content.push_back(ui::paint(ui::t("請先登入，才看得到自己的取餐提醒。", "Please log in to see your alerts."),
                                    ui::color::YELLOW));
    } else {
        addDueReservations(content, user->studentId, reservations, catalog, clock());
        content.push_back("");
        addNotices(content, user->studentId, store);
    }
    ui::clearScreen(io.out);
    printBlock(io, ui::box(content, boxWidth(), ui::color::LINE, "🔔 " + ui::t("取餐提醒", "Pickup alerts")));
    if (user != nullptr) {
        store.markAllRead(user->studentId);  // 看過了，🔔 的數字就不再算這些通知
    }
    ui::readLine(io, ui::t("按 Enter 返回 > ", "Press Enter to go back > "));
}

void registerPickupFeature(const std::filesystem::path& path) {
    {
        const auto lock = common::FileLock::acquire(path);  // 另一個視窗正在存檔時，等它存完再讀
        notices().load(path);
    }
    // 畫首頁前、直接按 Enter 重新整理時重新讀取餐通知
    ui::addDataRefresher([] { notices().refresh(); });
    ui::registerFeature(ui::Feature::PickupReminder, [](ui::Io& io) {
        notices().refresh();  // 進入時重新讀檔：店家視窗剛送的通知看得到
        runPickup(io, notices(), schedule::reservations(), menu::catalog(), schedule::nowTaipei);
    });
    ui::setReminderCounter([] {
        // 每次畫前台首頁時：先把到時間的預約送出成訂單（送出後會變成 🔔 通知），再算提醒數
        schedule::submitDueReservations();
        notices().refresh();  // 店家視窗剛接單送出的通知，首頁 🔔 按 Enter 就算進去
        const common::User* user = account::currentUser();
        return user ? bellCount(user->studentId, notices(), schedule::reservations(), schedule::nowTaipei()) : 0;
    });
}

}  // namespace pickup
