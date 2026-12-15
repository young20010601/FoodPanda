#include "ranking/ranking.h"

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <sstream>
#include <system_error>

#include "account/account.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "ui/app.h"
#include "ui/features.h"

namespace ranking {

namespace {

constexpr char SEPARATOR = '|';
constexpr std::size_t DEPT_WIDTH = 10;   // 最長的「工科海洋系」寬 10
// 一行除了長條以外的寬度：獎牌 2、名次 2、系名 10、單數 10、「 ← 你」5、空白和框線，留一點空間
constexpr std::size_t BAR_OVERHEAD = 44;

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }

// 單數最多的系長條有幾格：畫面變寬時長條跟著變長，單數欄靠右（框 64 格時是 20）
std::size_t barWidth() { return boxWidth() - BAR_OVERHEAD; }
constexpr int HOME_COUNT = 3;            // 首頁小卡片顯示前三名

// 系所在 account::departments() 裡的位置，同單數時用來決定先後，讓排行每次都一樣
std::size_t departmentOrder(const std::string& department) {
    const auto& list = account::departments();
    return static_cast<std::size_t>(std::find(list.begin(), list.end(), department) - list.begin());
}

std::string padLeft(const std::string& text, std::size_t width) {
    const std::size_t w = ui::displayWidth(text);
    return w >= width ? text : std::string(width - w, ' ') + text;
}

std::string repeat(const std::string& piece, std::size_t count) {
    std::string text;
    for (std::size_t i = 0; i < count; ++i) {
        text += piece;
    }
    return text;
}

std::string ordersText(int orders) { return std::to_string(orders) + ui::t(" 單", " orders"); }

std::string row(const Entry& e, int maxOrders, bool mine) {
    static const std::vector<std::string> medals = {"🥇", "🥈", "🥉"};
    const std::string medal = e.rank >= 1 && e.rank <= 3 ? medals[static_cast<std::size_t>(e.rank - 1)] : "  ";
    // 長條長度跟單數成正比，有單的系至少 1 格
    const std::size_t bar =
        maxOrders > 0 ? std::max<std::size_t>(1, static_cast<std::size_t>(e.orders) * barWidth() /
                                                     static_cast<std::size_t>(maxOrders))
                      : 0;
    std::string dept = ui::padRight(e.department, DEPT_WIDTH);
    if (mine) {
        dept = ui::paint(dept, ui::color::KEY);
    }
    std::string line = medal + " " + padLeft(std::to_string(e.rank), 2) + "  " + dept + " " +
                       ui::paint(ui::padRight(repeat("━", bar), barWidth()), mine ? ui::color::KEY : ui::color::YELLOW) +
                       " " + padLeft(ordersText(e.orders), 10);
    if (mine) {
        line += ui::paint(ui::t(" ← 你", " ← you"), ui::color::KEY);
    }
    return line;
}

// 把前三名放到首頁的小卡片
void refreshHome() {
    std::vector<ui::RankEntry> top;
    for (const auto& e : store().ranking()) {
        if (static_cast<int>(top.size()) == HOME_COUNT) {
            break;
        }
        top.push_back({e.department, e.orders});
    }
    ui::setRanking(top);
}

}  // namespace

int RankingStore::load(const std::filesystem::path& path) {
    path_ = path;
    counts_.clear();
    snapshot_ = common::readFile(path).value_or("");  // 在解析之前讀：快照只會比資料舊，不會比較新而漏讀

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        addDefaults();
        save();  // 存不進去也沒關係，示範單數仍在記憶體裡可以用
        return 0;
    }

    std::ifstream file(path);
    int skipped = 0;
    while (const auto line = common::readLine(file)) {
        if (line->empty()) {
            continue;
        }
        const auto bar = line->find(SEPARATOR);
        if (bar == std::string::npos) {
            ++skipped;
            continue;
        }
        const std::string department = line->substr(0, bar);
        const auto orders = common::parseInt(line->substr(bar + 1));
        if (!account::isValidDepartment(department) || !orders || *orders < 0 || counts_.contains(department)) {
            ++skipped;
            continue;
        }
        counts_[department] = *orders;
    }
    return skipped;
}

bool RankingStore::save() const {
    if (path_.empty()) {
        return false;
    }
    std::error_code ec;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
    }
    std::ostringstream file;
    // 依系所清單的順序寫，檔案比較好讀
    for (const auto& department : account::departments()) {
        const auto it = counts_.find(department);
        if (it != counts_.end()) {
            file << department << SEPARATOR << it->second << '\n';
        }
    }
    // 先寫暫存檔再整個換掉，另一個視窗不會讀到寫一半的檔
    if (!common::writeFileAtomically(path_, file.str())) {
        return false;
    }
    snapshot_ = file.str();
    return true;
}

bool RankingStore::reloadLocked() {
    if (path_.empty()) {
        return false;
    }
    const std::optional<std::string> current = common::readFile(path_);
    if (!current || *current == snapshot_) {
        return false;
    }
    load(path_);
    return true;
}

bool RankingStore::refresh() {
    if (path_.empty()) {
        return false;
    }
    const auto lock = common::FileLock::acquire(path_);
    return lock && reloadLocked();
}

bool RankingStore::recordOrder(const common::User& user) {
    if (!account::isValidDepartment(user.department)) {
        return false;
    }
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return false;
    }
    reloadLocked();
    int& count = counts_[user.department];
    ++count;
    if (!save()) {
        --count;
        if (count == 0) {
            counts_.erase(user.department);
        }
        return false;
    }
    return true;
}

int RankingStore::ordersOf(const std::string& department) const {
    const auto it = counts_.find(department);
    return it == counts_.end() ? 0 : it->second;
}

std::vector<Entry> RankingStore::ranking() const {
    std::vector<Entry> list;
    for (const auto& [department, orders] : counts_) {
        if (orders > 0) {
            list.push_back({department, orders, 0});
        }
    }
    std::sort(list.begin(), list.end(), [](const Entry& a, const Entry& b) {
        if (a.orders != b.orders) {
            return a.orders > b.orders;
        }
        return departmentOrder(a.department) < departmentOrder(b.department);
    });
    for (std::size_t i = 0; i < list.size(); ++i) {
        // 跟前一名同單數就同名次，否則名次 = 第幾個
        list[i].rank = i > 0 && list[i].orders == list[i - 1].orders ? list[i - 1].rank : static_cast<int>(i) + 1;
    }
    return list;
}

void RankingStore::addDefaults() {
    // 示範單數：送出訂單功能串接前，讓排行榜有東西可以展示
    counts_ = {
        {"資工系", 128}, {"電機系", 96}, {"經濟系", 71}, {"財金系", 64}, {"機械系", 52},
        {"醫學系", 47},  {"法律系", 39}, {"生機系", 23}, {"外文系", 18}, {"化工系", 15},
        {"心理系", 9},   {"森林系", 4},
    };
}

RankingStore& store() {
    static RankingStore data;
    return data;
}

bool recordOrder(const common::User& user) {
    if (!store().recordOrder(user)) {
        return false;
    }
    refreshHome();
    return true;
}

ui::Block renderRanking(const RankingStore& data, const common::User* me) {
    const auto list = data.ranking();
    ui::Block content = {
        ui::paint(ui::t("依各系同學累計的訂單數排名，每成立一筆訂單就即時更新",
                        "Ranked by total orders per department, updated live"),
                  ui::color::GRAY),
        "",
    };
    if (list.empty()) {
        content.push_back(ui::t("還沒有任何訂單，快來幫系上衝第一單！", "No orders yet. Be the first for your dept!"));
    }
    const int maxOrders = list.empty() ? 0 : list.front().orders;
    const Entry* myEntry = nullptr;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const bool mine = me != nullptr && list[i].department == me->department;
        if (mine) {
            myEntry = &list[i];
        }
        if (static_cast<int>(i) < TOP_COUNT) {
            content.push_back(row(list[i], maxOrders, mine));
        } else if (mine) {
            // 自己的系不在前幾名，也接在最後面顯示
            content.push_back(ui::paint("  ⋮", ui::color::GRAY));
            content.push_back(row(list[i], maxOrders, true));
        }
    }

    content.push_back("");
    if (me == nullptr) {
        content.push_back(ui::paint(ui::t("登入後可以看到你的系所排第幾名（首頁 👤 帳號）",
                                          "Log in to see your department's rank (👤 Account)"),
                                    ui::color::GRAY));
    } else if (myEntry == nullptr) {
        content.push_back(ui::t("你的系所：", "Your dept: ") + me->department +
                          ui::t("・還沒有訂單，快來衝第一單！", " · no orders yet!"));
    } else {
        content.push_back(ui::t("你的系所：", "Your dept: ") + ui::paint(me->department, ui::color::BOLD) +
                          ui::t("・第 ", " · #") + std::to_string(myEntry->rank) + ui::t(" 名・", " · ") +
                          ordersText(myEntry->orders));
    }
    return ui::box(content, boxWidth(), ui::color::YELLOW, "🏆 " + ui::t("系所排行榜", "Dept. ranking"));
}

void registerRankingFeature(const std::filesystem::path& path) {
    {
        const auto lock = common::FileLock::acquire(path);  // 另一個視窗正在存檔時，等它存完再讀
        store().load(path);
    }
    refreshHome();
    // 畫首頁前、直接按 Enter 重新整理時重新讀檔，另一個視窗的訂單也算進首頁前三名；有變才更新
    ui::addDataRefresher([] {
        if (store().refresh()) {
            refreshHome();
        }
    });
    ui::registerFeature(ui::Feature::DeptRanking, [](ui::Io& io) {
        store().refresh();
        // 每次重畫都重新算排行，訂單一成立名次就跟著變
        ui::runScreen(io, [](ui::Hotkeys&) { return renderRanking(store(), account::currentUser()); });
    });
}

}  // namespace ranking
