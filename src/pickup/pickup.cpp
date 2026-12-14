#include "pickup/pickup.h"

#include <algorithm>
#include <fstream>
#include <optional>
#include <sstream>
#include <system_error>

#include "common/input.h"
#include "common/safe_file.h"

namespace pickup {

namespace {

constexpr char SEPARATOR = '|';
constexpr std::size_t NOTICE_FIELDS = 7;  // N|編號|學號|時間|看過|店名|訊息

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

}  // namespace

bool isValidText(const std::string& text) {
    return !text.empty() && text.size() <= MAX_TEXT_BYTES && text.find(SEPARATOR) == std::string::npos &&
           std::all_of(text.begin(), text.end(), [](char c) {
               const auto byte = static_cast<unsigned char>(c);
               return byte >= 0x20 && byte != 0x7f;
           });
}

int NoticeStore::load(const std::filesystem::path& path) {
    path_ = path;
    notices_.clear();
    nextId_ = 1;
    snapshot_ = common::readFile(path).value_or("");

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return 0;  // 還沒有任何通知；第一次通知時才建立檔案
    }
    std::ifstream file(path);
    int skipped = 0;
    while (const auto line = common::readLine(file)) {
        if (line->empty()) {
            continue;
        }
        const auto f = split(*line);
        if (f.size() == NOTICE_FIELDS && f[0] == "N") {
            const auto id = common::parseInt(f[1]);
            const auto time = schedule::parseTime(f[3]);
            const bool duplicate =
                id && std::any_of(notices_.begin(), notices_.end(), [&id](const Notice& n) { return n.id == *id; });
            if (id && *id > 0 && !duplicate && isValidText(f[2]) && time && (f[4] == "0" || f[4] == "1") &&
                isValidText(f[5]) && isValidText(f[6])) {
                notices_.push_back({*id, f[2], *time, f[5], f[6], f[4] == "1"});
                nextId_ = std::max(nextId_, *id + 1);
                continue;
            }
        }
        ++skipped;
    }
    return skipped;
}

bool NoticeStore::save() const {
    if (path_.empty()) {
        return false;
    }
    std::error_code ec;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
    }
    std::ostringstream file;
    for (const auto& n : notices_) {
        file << 'N' << SEPARATOR << n.id << SEPARATOR << n.studentId << SEPARATOR << schedule::formatTime(n.time)
             << SEPARATOR << (n.read ? '1' : '0') << SEPARATOR << n.storeName << SEPARATOR << n.message << '\n';
    }
    // 先寫暫存檔再整個換掉，另一個視窗不會讀到寫一半的檔
    if (!common::writeFileAtomically(path_, file.str())) {
        return false;
    }
    snapshot_ = file.str();
    return true;
}

void NoticeStore::reloadLocked() {
    const std::optional<std::string> current = common::readFile(path_);
    if (current.value_or("") == snapshot_) {
        return;
    }
    load(path_);
}

void NoticeStore::refresh() {
    if (path_.empty()) {
        return;
    }
    if (const auto lock = common::FileLock::acquire(path_)) {
        reloadLocked();
    }
}

int NoticeStore::notify(const std::string& studentId, const std::string& storeName, const std::string& message,
                        schedule::Minutes time) {
    if (!isValidText(studentId) || !isValidText(storeName) || !isValidText(message)) {
        return 0;
    }
    // 上鎖後重新讀檔：另一個視窗剛寫的通知不會被蓋掉，編號也在這之後才決定。
    // 搶不到鎖時只留在這次執行的記憶體裡（跟存不進去一樣）
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (lock) {
        reloadLocked();
    }
    const int id = nextId_++;
    notices_.push_back({id, studentId, time, storeName, message, false});

    // 每個人只留最新的 MAX_NOTICES_PER_USER 則，避免檔案一直變大
    const auto mine = of(studentId);
    if (mine.size() > MAX_NOTICES_PER_USER) {
        std::vector<int> oldIds;
        for (std::size_t i = MAX_NOTICES_PER_USER; i < mine.size(); ++i) {
            oldIds.push_back(mine[i]->id);
        }
        std::erase_if(notices_, [&oldIds](const Notice& n) {
            return std::find(oldIds.begin(), oldIds.end(), n.id) != oldIds.end();
        });
    }
    if (lock) {
        save();  // 存不進去也沒關係，這次執行期間通知仍在記憶體裡
    }
    return id;
}

std::vector<const Notice*> NoticeStore::of(const std::string& studentId) const {
    std::vector<const Notice*> result;
    for (const auto& n : notices_) {
        if (n.studentId == studentId) {
            result.push_back(&n);
        }
    }
    // 由新到舊；同一分鐘的用編號排，後通知的在前
    std::sort(result.begin(), result.end(), [](const Notice* a, const Notice* b) {
        return a->time != b->time ? a->time > b->time : a->id > b->id;
    });
    return result;
}

int NoticeStore::unreadCount(const std::string& studentId) const {
    return static_cast<int>(std::count_if(notices_.begin(), notices_.end(), [&studentId](const Notice& n) {
        return n.studentId == studentId && !n.read;
    }));
}

void NoticeStore::markAllRead(const std::string& studentId) {
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (lock) {
        reloadLocked();
    }
    bool changed = false;
    for (auto& n : notices_) {
        if (n.studentId == studentId && !n.read) {
            n.read = true;
            changed = true;
        }
    }
    if (changed && lock) {
        save();
    }
}

NoticeStore& notices() {
    static NoticeStore data;
    return data;
}

bool notify(const std::string& studentId, const std::string& storeName, const std::string& message) {
    return notices().notify(studentId, storeName, message, schedule::nowTaipei()) != 0;
}

}  // namespace pickup
