#include "blacklist/blacklist.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cctype>
#include <fstream>
#include <sstream>
#include <system_error>

#include "account/account.h"
#include "common/input.h"
#include "common/safe_file.h"

namespace blacklist {

namespace {

const char* FIELD_ALIAS = "ALIAS";
const char* FIELD_RECORD = "RECORD";

std::vector<std::string> splitFields(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream input(line);
    while (std::getline(input, field, '|')) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == '|') {
        fields.push_back("");
    }
    return fields;
}

std::string normalizeName(const std::string& name) {
    std::string result = name;
    const std::size_t first = result.find_first_not_of(' ');
    if (first == std::string::npos) {
        return "";
    }
    result.erase(0, first);
    while (!result.empty() && result.back() == ' ') {
        result.pop_back();
    }
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char ch) {
        if (ch >= 'A' && ch <= 'Z') {
            return static_cast<char>(ch - 'A' + 'a');
        }
        return static_cast<char>(ch);
    });
    return result;
}

bool parseDigits(const std::string& value, std::size_t start, std::size_t length, int& number) {
    if (start + length > value.size()) {
        return false;
    }
    for (std::size_t i = start; i < start + length; ++i) {
        if (value[i] < '0' || value[i] > '9') {
            return false;
        }
    }
    const char* begin = value.data() + start;
    const char* end = begin + length;
    const auto [ptr, error] = std::from_chars(begin, end, number);
    return error == std::errc() && ptr == end;
}

std::string nowText() {
    const std::chrono::zoned_time time{
        "Asia/Taipei",
        std::chrono::floor<std::chrono::minutes>(std::chrono::system_clock::now())};
    // 用台北的當地時間；get_sys_time() 會換回 UTC，比台灣時間少 8 小時
    const std::chrono::local_seconds seconds =
        std::chrono::floor<std::chrono::seconds>(time.get_local_time());
    const std::chrono::year_month_day date{std::chrono::floor<std::chrono::days>(seconds)};
    const std::chrono::hh_mm_ss<std::chrono::seconds> clock{
        seconds - std::chrono::floor<std::chrono::days>(seconds)};
    std::ostringstream out;
    out << date.year() << '-'
        << (static_cast<unsigned int>(date.month()) < 10 ? "0" : "")
        << static_cast<unsigned int>(date.month()) << '-'
        << (static_cast<unsigned int>(date.day()) < 10 ? "0" : "")
        << static_cast<unsigned int>(date.day()) << ' '
        << (clock.hours().count() < 10 ? "0" : "") << clock.hours().count() << ':'
        << (clock.minutes().count() < 10 ? "0" : "") << clock.minutes().count();
    return out.str();
}

}  // namespace

bool validTimestamp(const std::string& value) {
    if (value.size() != 16 || value[4] != '-' || value[7] != '-' ||
        value[10] != ' ' || value[13] != ':') {
        return false;
    }
    int yearValue = 0;
    int monthValue = 0;
    int dayValue = 0;
    int hourValue = 0;
    int minuteValue = 0;
    if (!parseDigits(value, 0, 4, yearValue) ||
        !parseDigits(value, 5, 2, monthValue) ||
        !parseDigits(value, 8, 2, dayValue) ||
        !parseDigits(value, 11, 2, hourValue) ||
        !parseDigits(value, 14, 2, minuteValue)) {
        return false;
    }
    const std::chrono::year_month_day date{
        std::chrono::year{yearValue},
        std::chrono::month{static_cast<unsigned int>(monthValue)},
        std::chrono::day{static_cast<unsigned int>(dayValue)}};
    return date.ok() && hourValue >= 0 && hourValue <= 23 &&
           minuteValue >= 0 && minuteValue <= 59;
}

bool isValidAliasName(const std::string& name) {
    return account::isValidNickname(name);
}

bool isValidBehavior(const std::string& behavior) {
    if (behavior.empty() || behavior.find_first_not_of(' ') == std::string::npos ||
        behavior.size() > MAX_BEHAVIOR_BYTES) {
        return false;
    }
    if (behavior.find('|') != std::string::npos ||
        behavior.find('\n') != std::string::npos ||
        behavior.find('\r') != std::string::npos) {
        return false;
    }
    for (const unsigned char ch : behavior) {
        if (ch < 32 || ch == 127) {
            return false;
        }
    }
    return true;
}

std::string maskedNickname(const std::string& nickname) {
    std::vector<std::size_t> points;
    for (std::size_t i = 0; i < nickname.size();) {
        const unsigned char first = static_cast<unsigned char>(nickname[i]);
        std::size_t length = 1;
        if ((first & 0xE0) == 0xC0) {
            length = 2;
        } else if ((first & 0xF0) == 0xE0) {
            length = 3;
        } else if ((first & 0xF8) == 0xF0) {
            length = 4;
        }
        points.push_back(i);
        i += length;
    }
    if (points.empty()) {
        return "O";
    }
    if (points.size() == 1) {
        return "O";
    }

    std::size_t endPoint = points.back();
    std::size_t endLength = 1;
    const unsigned char first = static_cast<unsigned char>(nickname[endPoint]);
    if ((first & 0xE0) == 0xC0) endLength = 2;
    else if ((first & 0xF0) == 0xE0) endLength = 3;
    else if ((first & 0xF8) == 0xF0) endLength = 4;

    std::string result = nickname.substr(0, points[1]);
    result.push_back('O');
    if (points.size() > 2) {
        result += nickname.substr(endPoint, endLength);
    }
    return result;
}

bool BlacklistStore::load(const std::filesystem::path& path, std::string& error) {
    path_ = path;
    aliases_.clear();
    records_.clear();
    nextAliasId_ = 1;
    nextRecordId_ = 1;
    error.clear();

    std::error_code fileError;
    if (!std::filesystem::exists(path, fileError) || fileError) {
        if (fileError) {
            error = "無法檢查奧客紀錄資料檔：" + fileError.message();
            return false;
        }
        const auto parent = path.parent_path();
        if (!parent.empty()) {
            std::filesystem::create_directories(parent, fileError);
            if (fileError) {
                error = "無法建立奧客紀錄資料夾：" + fileError.message();
                return false;
            }
        }
        return save();
    }

    // 快照要在解析之前讀：檔案剛好被另一個視窗換掉時，快照只會比解析的資料舊（下次多重新讀一次），不會比較新而漏讀
    const std::string snapshot = common::readFile(path).value_or("");
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "無法讀取奧客紀錄資料檔。";
        return false;
    }
    std::string line;
    std::size_t lineNumber = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const auto fields = splitFields(line);
        if (fields.empty()) {
            error = "奧客紀錄資料第 " + std::to_string(lineNumber) + " 行格式錯誤。";
            return false;
        }
        if (fields[0] == "BLACKLIST" && fields.size() == 3) {
            const auto aliasId = common::parseInt(fields[1]);
            const auto recordId = common::parseInt(fields[2]);
            if (!aliasId || !recordId || *aliasId < 1 || *recordId < 1) {
                error = "奧客紀錄資料第 " + std::to_string(lineNumber) + " 行格式錯誤。";
                return false;
            }
            nextAliasId_ = *aliasId;
            nextRecordId_ = *recordId;
        } else if (fields[0] == FIELD_ALIAS && fields.size() == 4) {
            const auto id = common::parseInt(fields[1]);
            if (!id || *id < 1 || !account::isValidStudentId(fields[2]) ||
                !isValidAliasName(fields[3])) {
                error = "奧客紀錄資料第 " + std::to_string(lineNumber) + " 行格式錯誤。";
                return false;
            }
            if (std::any_of(aliases_.begin(), aliases_.end(), [id = *id](const CustomerAlias& alias) {
                    return alias.id == id;
                })) {
                error = "奧客紀錄資料第 " + std::to_string(lineNumber) + " 行格式錯誤。";
                return false;
            }
            aliases_.push_back({*id, account::normalizeStudentId(fields[2]), fields[3]});
            nextAliasId_ = std::max(nextAliasId_, *id + 1);
        } else if (fields[0] == FIELD_RECORD && fields.size() == 8) {
            const auto id = common::parseInt(fields[1]);
            const auto aliasId = common::parseInt(fields[3]);
            const auto storeId = common::parseInt(fields[4]);
            if (!id || *id < 1 || !account::isValidStudentId(fields[2]) ||
                !aliasId || *aliasId < 1 || !storeId || *storeId < 1 ||
                !isValidBehavior(fields[5]) || !validTimestamp(fields[6]) ||
                !validTimestamp(fields[7])) {
                error = "奧客紀錄資料第 " + std::to_string(lineNumber) + " 行格式錯誤。";
                return false;
            }
            const CustomerAlias* alias = nullptr;
            for (const auto& candidate : aliases_) {
                if (candidate.id == *aliasId) {
                    alias = &candidate;
                    break;
                }
            }
            if (alias == nullptr || alias->studentId != account::normalizeStudentId(fields[2])) {
                error = "奧客紀錄資料第 " + std::to_string(lineNumber) + " 行格式錯誤。";
                return false;
            }
            if (std::any_of(records_.begin(), records_.end(), [id = *id](const BehaviorRecord& record) {
                    return record.id == id;
                })) {
                error = "奧客紀錄資料第 " + std::to_string(lineNumber) + " 行格式錯誤。";
                return false;
            }
            records_.push_back({*id, account::normalizeStudentId(fields[2]), *aliasId,
                                *storeId, fields[5], fields[6], fields[7]});
            nextRecordId_ = std::max(nextRecordId_, *id + 1);
        } else {
            error = "奧客紀錄資料第 " + std::to_string(lineNumber) + " 行格式錯誤。";
            return false;
        }
    }
    if (input.bad()) {
        error = "讀取奧客紀錄資料檔失敗。";
        return false;
    }
    snapshot_ = snapshot;
    return true;
}

bool BlacklistStore::reloadLocked() {
    const std::optional<std::string> current = common::readFile(path_);
    if (path_.empty() || !current || *current == snapshot_) {
        return true;
    }
    // 讀進另一份再換掉：load 讀到一半發現格式錯誤時，手上的資料不會被清空
    BlacklistStore fresh;
    std::string error;
    if (!fresh.load(path_, error)) {
        return false;
    }
    *this = std::move(fresh);
    return true;
}

void BlacklistStore::refresh() {
    if (path_.empty()) {
        return;
    }
    if (const auto lock = common::FileLock::acquire(path_)) {
        reloadLocked();
    }
}

bool BlacklistStore::save() const {
    const auto parent = path_.parent_path();
    std::error_code fileError;
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, fileError);
        if (fileError) return false;
    }
    std::ostringstream output;
    output << "BLACKLIST|" << nextAliasId_ << '|' << nextRecordId_ << '\n';
    for (const auto& alias : aliases_) {
        output << "ALIAS|" << alias.id << '|' << alias.studentId << '|' << alias.name << '\n';
    }
    for (const auto& record : records_) {
        output << "RECORD|" << record.id << '|' << record.studentId << '|'
               << record.aliasId << '|' << record.storeId << '|'
               << record.behavior << '|' << record.occurredAt << '|'
               << record.createdAt << '\n';
    }
    // 先寫暫存檔再整個換掉，另一個視窗不會讀到寫一半的檔
    if (!common::writeFileAtomically(path_, output.str())) return false;
    snapshot_ = output.str();
    return true;
}

std::vector<CustomerAlias> BlacklistStore::aliasesOf(const std::string& studentId) const {
    std::vector<CustomerAlias> result;
    const std::string normalized = account::normalizeStudentId(studentId);
    for (const auto& alias : aliases_) {
        if (alias.studentId == normalized) result.push_back(alias);
    }
    return result;
}

std::vector<BehaviorRecord> BlacklistStore::recordsOf(const std::string& studentId) const {
    std::vector<BehaviorRecord> result;
    const std::string normalized = account::normalizeStudentId(studentId);
    for (const auto& record : records_) {
        if (record.studentId == normalized) result.push_back(record);
    }
    std::sort(result.begin(), result.end(), [](const BehaviorRecord& left, const BehaviorRecord& right) {
        if (left.occurredAt != right.occurredAt) return left.occurredAt > right.occurredAt;
        return left.id > right.id;
    });
    return result;
}

std::vector<BehaviorRecord> BlacklistStore::recordsOfStore(int storeId) const {
    std::vector<BehaviorRecord> result;
    for (const BehaviorRecord& record : records_) {
        if (record.storeId == storeId) {
            result.push_back(record);
        }
    }
    std::sort(result.begin(), result.end(), [](const BehaviorRecord& left, const BehaviorRecord& right) {
        if (left.occurredAt != right.occurredAt) {
            return left.occurredAt > right.occurredAt;
        }
        return left.id > right.id;
    });
    return result;
}

std::size_t BlacklistStore::recordCount(const std::string& studentId) const {
    return recordsOf(studentId).size();
}

const CustomerAlias* BlacklistStore::findAlias(int aliasId) const {
    for (const auto& alias : aliases_) {
        if (alias.id == aliasId) return &alias;
    }
    return nullptr;
}

AddResult BlacklistStore::addAlias(const std::string& studentId, const std::string& name) {
    const std::string normalizedId = account::normalizeStudentId(studentId);
    if (!account::isValidStudentId(normalizedId)) return AddResult::InvalidStudentId;
    if (!isValidAliasName(name)) return AddResult::InvalidAlias;
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) return AddResult::SaveFailed;  // 另一個視窗拿著鎖太久：當成存不進去，什麼都不改
    if (!reloadLocked()) return AddResult::SaveFailed;  // 資料檔格式錯誤：不存檔，免得蓋掉別家店的紀錄

    const std::vector<CustomerAlias> existing = aliasesOf(normalizedId);
    const std::string normalizedName = normalizeName(name);
    for (const auto& alias : existing) {
        if (normalizeName(alias.name) == normalizedName) return AddResult::AliasExists;
    }
    if (existing.size() >= MAX_ALIASES_PER_CUSTOMER) return AddResult::AliasLimit;
    aliases_.push_back({nextAliasId_++, normalizedId, name});
    if (!save()) {
        aliases_.pop_back();
        --nextAliasId_;
        return AddResult::SaveFailed;
    }
    return AddResult::Ok;
}

AddResult BlacklistStore::addRecord(const std::string& studentId, int aliasId, int storeId,
                                    const std::string& behavior, const std::string& occurredAt) {
    const std::string normalizedId = account::normalizeStudentId(studentId);
    if (!account::isValidStudentId(normalizedId)) return AddResult::InvalidStudentId;
    if (!isValidBehavior(behavior)) return AddResult::InvalidBehavior;
    if (!validTimestamp(occurredAt)) return AddResult::InvalidTime;
    if (storeId <= 0) return AddResult::InvalidStore;
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) return AddResult::SaveFailed;  // 另一個視窗拿著鎖太久：當成存不進去，什麼都不改
    if (!reloadLocked()) return AddResult::SaveFailed;  // 資料檔格式錯誤：不存檔，免得蓋掉別家店的紀錄
    const CustomerAlias* alias = findAlias(aliasId);
    if (alias == nullptr || alias->studentId != normalizedId) return AddResult::InvalidAlias;

    records_.push_back({nextRecordId_++, normalizedId, aliasId, storeId,
                        behavior, occurredAt, nowText()});
    if (!save()) {
        records_.pop_back();
        --nextRecordId_;
        return AddResult::SaveFailed;
    }
    return AddResult::Ok;
}

AddResult BlacklistStore::updateRecord(int recordId, int storeId, int aliasId,
                                       const std::string& behavior, const std::string& occurredAt) {
    if (storeId <= 0) return AddResult::InvalidStore;
    if (!isValidBehavior(behavior)) return AddResult::InvalidBehavior;
    if (!validTimestamp(occurredAt)) return AddResult::InvalidTime;
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) return AddResult::SaveFailed;  // 另一個視窗拿著鎖太久：當成存不進去，什麼都不改
    if (!reloadLocked()) return AddResult::SaveFailed;  // 資料檔格式錯誤：不存檔，免得蓋掉別家店的紀錄
    for (auto& record : records_) {
        if (record.id != recordId) continue;
        if (record.storeId != storeId) return AddResult::InvalidStore;
        const CustomerAlias* alias = findAlias(aliasId);
        if (alias == nullptr || alias->studentId != record.studentId) return AddResult::InvalidAlias;
        const BehaviorRecord oldRecord = record;
        record.aliasId = aliasId;
        record.behavior = behavior;
        record.occurredAt = occurredAt;
        if (!save()) {
            record = oldRecord;
            return AddResult::SaveFailed;
        }
        return AddResult::Ok;
    }
    return AddResult::InvalidBehavior;
}

bool BlacklistStore::removeRecord(int recordId, int storeId) {
    const auto lock = common::FileLock::acquire(path_);
    if (!lock) return false;
    if (!reloadLocked()) return false;
    for (std::size_t i = 0; i < records_.size(); ++i) {
        if (records_[i].id != recordId) continue;
        if (records_[i].storeId != storeId) return false;
        const BehaviorRecord removed = records_[i];
        records_.erase(records_.begin() + static_cast<std::ptrdiff_t>(i));
        if (!save()) {
            records_.insert(records_.begin() + static_cast<std::ptrdiff_t>(i), removed);
            return false;
        }
        return true;
    }
    return false;
}

BlacklistStore& store() {
    static BlacklistStore instance;
    static bool loaded = false;
    if (!loaded) {
        std::string error;
        const auto lock = common::FileLock::acquire(DEFAULT_PATH);  // 另一個視窗正在存檔時，等它存完再讀
        instance.load(DEFAULT_PATH, error);
        loaded = true;
    }
    return instance;
}

}  // namespace blacklist
