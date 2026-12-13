#include "schedule/schedule.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>

#include "common/input.h"
#include "ui/widgets.h"

namespace schedule {

namespace {

constexpr char SEPARATOR = '|';
constexpr std::size_t OLD_RESERVATION_FIELDS = 5;  // 舊格式：R|預約編號|學號|日期 時間|店家編號
constexpr std::size_t RESERVATION_FIELDS = 6;      // R|預約編號|學號|日期 時間|店家編號|已付金額
constexpr std::size_t LINE_FIELDS = 4;             // L|預約編號|餐點編號|數量
constexpr int TAIPEI_UTC_OFFSET_HOURS = 8;

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream stream(line);
    while (std::getline(stream, field, SEPARATOR)) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == SEPARATOR) {
        fields.emplace_back();  // getline 不會回傳最後一個空欄位
    }
    return fields;
}

// text 從 pos 開始的 count 個字元都是數字時，回傳它們代表的整數
std::optional<int> digitsAt(const std::string& text, std::size_t pos, std::size_t count) {
    if (pos + count > text.size()) {
        return std::nullopt;
    }
    int value = 0;
    for (std::size_t i = pos; i < pos + count; ++i) {
        if (text[i] < '0' || text[i] > '9') {
            return std::nullopt;
        }
        value = value * 10 + (text[i] - '0');
    }
    return value;
}

bool isValidStudentId(const std::string& id) {
    return !id.empty() && id.find(SEPARATOR) == std::string::npos &&
           std::all_of(id.begin(), id.end(), [](char c) { return static_cast<unsigned char>(c) >= 0x20; });
}

}  // namespace

Minutes nowTaipei() {
    const auto utc = std::chrono::floor<std::chrono::minutes>(std::chrono::system_clock::now());
    return Minutes{utc.time_since_epoch() + std::chrono::hours{TAIPEI_UTC_OFFSET_HOURS}};
}

std::string formatTime(Minutes time) {
    const auto day = std::chrono::floor<std::chrono::days>(time);
    const std::chrono::year_month_day ymd{day};
    const std::chrono::hh_mm_ss clock{time - day};
    std::ostringstream out;
    out << std::setfill('0') << std::setw(4) << static_cast<int>(ymd.year()) << '-' << std::setw(2)
        << static_cast<unsigned>(ymd.month()) << '-' << std::setw(2) << static_cast<unsigned>(ymd.day()) << ' '
        << std::setw(2) << clock.hours().count() << ':' << std::setw(2) << clock.minutes().count();
    return out.str();
}

std::optional<Minutes> parseTime(const std::string& text) {
    // 固定格式 YYYY-MM-DD HH:MM，共 16 個字元
    if (text.size() != 16 || text[4] != '-' || text[7] != '-' || text[10] != ' ' || text[13] != ':') {
        return std::nullopt;
    }
    const auto y = digitsAt(text, 0, 4);
    const auto m = digitsAt(text, 5, 2);
    const auto d = digitsAt(text, 8, 2);
    const auto clock = parseClock(text.substr(11));
    if (!y || !m || !d || !clock) {
        return std::nullopt;
    }
    const std::chrono::year_month_day ymd{std::chrono::year{*y}, std::chrono::month{static_cast<unsigned>(*m)},
                                          std::chrono::day{static_cast<unsigned>(*d)}};
    if (!ymd.ok()) {
        return std::nullopt;
    }
    return std::chrono::local_days{ymd} + std::chrono::minutes{*clock};
}

std::optional<int> parseClock(const std::string& text) {
    // 全形冒號「：」換成半形，方便用中文輸入法的人
    std::string s = text;
    const std::string fullColon = "：";
    if (const auto pos = s.find(fullColon); pos != std::string::npos) {
        s.replace(pos, fullColon.size(), ":");
    }
    // 去掉前後空白
    const auto first = s.find_first_not_of(' ');
    const auto last = s.find_last_not_of(' ');
    if (first == std::string::npos) {
        return std::nullopt;
    }
    s = s.substr(first, last - first + 1);
    // H:MM 或 HH:MM
    const auto colon = s.find(':');
    if (colon == std::string::npos || colon == 0 || colon > 2 || s.size() != colon + 3) {
        return std::nullopt;
    }
    const auto hour = digitsAt(s, 0, colon);
    const auto minute = digitsAt(s, colon + 1, 2);
    if (!hour || !minute || *hour > 23 || *minute > 59) {
        return std::nullopt;
    }
    return *hour * 60 + *minute;
}

std::string checkTime(Minutes time, Minutes now) {
    if (time < now + std::chrono::minutes{MIN_LEAD_MINUTES}) {
        return ui::t("預約時間至少要在 " + std::to_string(MIN_LEAD_MINUTES) + " 分鐘後，讓店家有時間備餐。",
                     "Please pick a time at least " + std::to_string(MIN_LEAD_MINUTES) + " minutes from now.");
    }
    const auto lastDayEnd = std::chrono::floor<std::chrono::days>(now) + std::chrono::days{DAYS_TO_CHOOSE};
    if (time >= lastDayEnd) {
        return ui::t("只能預約今天起 " + std::to_string(DAYS_TO_CHOOSE) + " 天內。",
                     "You can only book within " + std::to_string(DAYS_TO_CHOOSE) + " days.");
    }
    return "";
}

int totalPrice(const Reservation& reservation, const common::Store* store) {
    if (store == nullptr) {
        return 0;
    }
    int total = 0;
    for (const auto& line : reservation.lines) {
        for (const auto& item : store->items) {
            if (item.id == line.itemId) {
                total += item.price * line.quantity;
            }
        }
    }
    return total;
}

int ScheduleStore::load(const std::filesystem::path& path) {
    path_ = path;
    reservations_.clear();
    nextId_ = 1;

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return 0;  // 還沒有人預約過；第一次新增預約時才建立檔案
    }
    std::ifstream file(path);
    int skipped = 0;
    while (const auto line = common::readLine(file)) {
        if (line->empty()) {
            continue;
        }
        const auto f = split(*line);
        const auto id = f.size() > 1 ? common::parseInt(f[1]) : std::nullopt;
        if (f[0] == "R" && (f.size() == RESERVATION_FIELDS || f.size() == OLD_RESERVATION_FIELDS) && id && *id > 0 &&
            !find(*id) && isValidStudentId(f[2])) {
            const auto time = parseTime(f[3]);
            const auto storeId = common::parseInt(f[4]);
            // 舊格式沒有已付金額，當作 0（沒付款）
            const auto paid = f.size() == RESERVATION_FIELDS ? common::parseInt(f[5]) : std::optional<int>{0};
            if (time && storeId && *storeId > 0 && paid && *paid >= 0) {
                reservations_.push_back({*id, f[2], *time, *storeId, {}, *paid});
                nextId_ = std::max(nextId_, *id + 1);
                continue;
            }
        }
        // 餐點要接在它的預約後面，預約那一行必須先出現
        if (f[0] == "L" && f.size() == LINE_FIELDS && id) {
            const auto target = std::find_if(reservations_.begin(), reservations_.end(),
                                             [&id](const Reservation& r) { return r.id == *id; });
            const auto itemId = common::parseInt(f[2]);
            const auto quantity = common::parseInt(f[3]);
            if (target != reservations_.end() && target->lines.size() < MAX_LINES && itemId && *itemId > 0 &&
                quantity && *quantity >= 1 && *quantity <= MAX_QUANTITY) {
                target->lines.push_back({*itemId, *quantity});
                continue;
            }
        }
        ++skipped;
    }
    // 沒有任何餐點的預約沒有意義，不保留
    std::erase_if(reservations_, [](const Reservation& r) { return r.lines.empty(); });
    return skipped;
}

bool ScheduleStore::save() const {
    if (path_.empty()) {
        return false;
    }
    std::error_code ec;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
    }
    std::ofstream file(path_);
    if (!file) {
        return false;
    }
    for (const auto& r : reservations_) {
        file << 'R' << SEPARATOR << r.id << SEPARATOR << r.studentId << SEPARATOR << formatTime(r.time) << SEPARATOR
             << r.storeId << SEPARATOR << r.paid << '\n';
        for (const auto& line : r.lines) {
            file << 'L' << SEPARATOR << r.id << SEPARATOR << line.itemId << SEPARATOR << line.quantity << '\n';
        }
    }
    return static_cast<bool>(file);
}

int ScheduleStore::add(Reservation reservation) {
    reservation.id = nextId_++;
    reservations_.push_back(std::move(reservation));
    save();  // 存不進去也沒關係，這次執行期間預約仍在記憶體裡
    return reservations_.back().id;
}

bool ScheduleStore::remove(int id) {
    const auto removed = std::erase_if(reservations_, [id](const Reservation& r) { return r.id == id; });
    if (removed == 0) {
        return false;
    }
    save();
    return true;
}

std::vector<const Reservation*> ScheduleStore::of(const std::string& studentId) const {
    std::vector<const Reservation*> list;
    for (const auto& r : reservations_) {
        if (r.studentId == studentId) {
            list.push_back(&r);
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const Reservation* a, const Reservation* b) { return a->time < b->time; });
    return list;
}

const Reservation* ScheduleStore::find(int id) const {
    const auto it = std::find_if(reservations_.begin(), reservations_.end(), [id](const Reservation& r) { return r.id == id; });
    return it == reservations_.end() ? nullptr : &*it;
}

int ScheduleStore::dueCount(const std::string& studentId, Minutes now) const {
    return static_cast<int>(std::count_if(reservations_.begin(), reservations_.end(), [&](const Reservation& r) {
        return r.studentId == studentId && r.time <= now;
    }));
}

}  // namespace schedule
