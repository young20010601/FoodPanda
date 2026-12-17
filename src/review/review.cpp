#include "review/review.h"

#include <algorithm>
#include <fstream>
#include <optional>
#include <sstream>
#include <system_error>

#include "account/account.h"
#include "common/input.h"
#include "common/safe_file.h"

namespace review {

namespace {

constexpr char SEPARATOR = '|';
constexpr std::size_t FIELD_COUNT = 10;  // R|編號|學號|暱稱|店家訂單編號|店家編號|時間|星等|評論|回覆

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

bool isValid(const Review& r) {
    return r.id > 0 && account::isValidStudentId(r.studentId) && account::isValidNickname(r.nickname) &&
           r.storeOrderId > 0 && r.storeId > 0 && r.stars >= MIN_STARS && r.stars <= MAX_STARS &&
           isValidText(r.text, true) && isValidText(r.reply, true);
}

// 同一分鐘的用編號排，後寫的算比較新
bool newer(const Review* a, const Review* b) { return a->time != b->time ? a->time > b->time : a->id > b->id; }

}  // namespace

bool isValidText(const std::string& text, bool allowEmpty) {
    if (text.empty()) {
        return allowEmpty;
    }
    if (text.size() > MAX_TEXT_BYTES || text.find_first_not_of(' ') == std::string::npos) {
        return false;
    }
    return std::all_of(text.begin(), text.end(), [](char c) {
        const auto byte = static_cast<unsigned char>(c);
        return c != SEPARATOR && byte >= 0x20 && byte != 0x7F;
    });
}

std::string starsText(int stars) {
    std::string text;
    for (int i = MIN_STARS; i <= MAX_STARS; ++i) {
        text += i <= stars ? "★" : "☆";
    }
    return text;
}

int ReviewStore::load(const std::filesystem::path& path) {
    path_ = path;
    common::retire(reviews_);  // 畫面可能還拿著舊評論的指標：留到回首頁才釋放
    reviews_.clear();
    nextId_ = 1;
    snapshot_ = common::readFile(path).value_or("");

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        save();  // 建立空檔；存不進去也沒關係，送出評論時會再試一次
        return 0;
    }
    std::ifstream file(path);
    int skipped = 0;
    while (const auto line = common::readLine(file)) {
        if (line->empty()) {
            continue;
        }
        const auto f = split(*line);
        if (f.size() == FIELD_COUNT && f[0] == "R") {
            const auto id = common::parseInt(f[1]);
            const auto storeOrderId = common::parseInt(f[4]);
            const auto storeId = common::parseInt(f[5]);
            const auto time = schedule::parseTime(f[6]);
            const auto stars = common::parseInt(f[7]);
            if (id && storeOrderId && storeId && time && stars && !find(*id) && !ofOrder(*storeOrderId)) {
                const Review r{*id, f[2], f[3], *storeOrderId, *storeId, *time, *stars, f[8], f[9]};
                if (isValid(r)) {
                    reviews_.push_back(r);
                    nextId_ = std::max(nextId_, *id + 1);
                    continue;
                }
            }
        }
        ++skipped;
    }
    return skipped;
}

void ReviewStore::reloadIfLoaded() {
    // 前台、後台可能是兩個同時開著的程式：修改前先讀最新的檔案，存檔才不會蓋掉對方剛寫的資料。
    // 檔案不存在或打不開時保留記憶體裡的資料，否則接著存檔會把其他評論洗掉
    if (path_.empty()) {
        return;
    }
    const std::optional<std::string> current = common::readFile(path_);
    if (!current || *current == snapshot_) {
        return;
    }
    load(path_);
}

void ReviewStore::refresh() {
    if (path_.empty()) {
        return;
    }
    if (const auto lock = common::FileLock::acquire(path_)) {
        reloadIfLoaded();
    }
}

bool ReviewStore::save() const {
    if (path_.empty()) {
        return false;
    }
    std::error_code ec;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
    }
    std::ostringstream file;
    for (const auto& r : reviews_) {
        file << 'R' << SEPARATOR << r.id << SEPARATOR << r.studentId << SEPARATOR << r.nickname << SEPARATOR
             << r.storeOrderId << SEPARATOR << r.storeId << SEPARATOR << schedule::formatTime(r.time) << SEPARATOR
             << r.stars << SEPARATOR << r.text << SEPARATOR << r.reply << '\n';
    }
    // 先寫暫存檔再整個換掉，另一個視窗不會讀到寫一半的檔
    if (!common::writeFileAtomically(path_, file.str())) {
        return false;
    }
    snapshot_ = file.str();
    return true;
}

int ReviewStore::add(const Review& draft) {
    // 上鎖後重新讀檔：另一個視窗剛寫的評論不會被蓋掉，編號也在這之後才決定
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return 0;  // 另一個視窗拿著鎖太久：當成存不進去，什麼都不改
    }
    reloadIfLoaded();
    Review r = draft;
    r.id = nextId_;
    r.reply.clear();
    if (!isValid(r) || ofOrder(r.storeOrderId)) {
        return 0;
    }
    reviews_.push_back(r);
    if (!save()) {
        reviews_.pop_back();  // 存不進去就不算送出
        return 0;
    }
    ++nextId_;
    return r.id;
}

const Review* ReviewStore::find(int id) const {
    const auto it = std::find_if(reviews_.begin(), reviews_.end(), [id](const Review& r) { return r.id == id; });
    return it == reviews_.end() ? nullptr : &*it;
}

const Review* ReviewStore::ofOrder(int storeOrderId) const {
    const auto it = std::find_if(reviews_.begin(), reviews_.end(),
                                 [storeOrderId](const Review& r) { return r.storeOrderId == storeOrderId; });
    return it == reviews_.end() ? nullptr : &*it;
}

std::vector<const Review*> ReviewStore::of(const std::string& studentId) const {
    std::vector<const Review*> result;
    for (const auto& r : reviews_) {
        if (r.studentId == studentId) {
            result.push_back(&r);
        }
    }
    std::sort(result.begin(), result.end(), newer);
    return result;
}

std::vector<const Review*> ReviewStore::ofStore(int storeId, SortOrder order) const {
    std::vector<const Review*> result;
    for (const auto& r : reviews_) {
        if (r.storeId == storeId) {
            result.push_back(&r);
        }
    }
    std::sort(result.begin(), result.end(), [order](const Review* a, const Review* b) {
        if (order != SortOrder::Newest && a->stars != b->stars) {
            return order == SortOrder::HighestFirst ? a->stars > b->stars : a->stars < b->stars;
        }
        return newer(a, b);
    });
    return result;
}

Summary ReviewStore::summary(int storeId) const {
    Summary s;
    int total = 0;
    for (const auto& r : reviews_) {
        if (r.storeId == storeId) {
            ++s.count;
            total += r.stars;
        }
    }
    if (s.count > 0) {
        s.average10 = (total * 10 * 2 + s.count) / (s.count * 2);  // 乘 10 後四捨五入，只用整數
    }
    return s;
}

bool ReviewStore::reply(int id, const std::string& text) {
    if (!isValidText(text, false)) {
        return false;
    }
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return false;  // 另一個視窗拿著鎖太久：當成存不進去，什麼都不改
    }
    reloadIfLoaded();
    const auto it = std::find_if(reviews_.begin(), reviews_.end(), [id](const Review& r) { return r.id == id; });
    if (it == reviews_.end()) {
        return false;
    }
    const std::string before = it->reply;
    it->reply = text;
    if (!save()) {
        it->reply = before;
        return false;
    }
    return true;
}

ReviewStore& reviews() {
    static ReviewStore data;
    return data;
}

}  // namespace review
