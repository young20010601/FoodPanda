#include "account/account.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <random>
#include <sstream>
#include <string_view>
#include <system_error>

#include "common/input.h"
#include "common/safe_file.h"
#include "ui/widgets.h"

namespace account {

namespace {

constexpr char SEPARATOR = '|';
constexpr std::size_t FIELD_COUNT = 5;  // 學號|暱稱|系所|salt|雜湊
constexpr int HASH_ROUNDS = 10000;

// FNV-1a 64 位元雜湊的常數，演算法出處：
// Fowler–Noll–Vo hash function，http://www.isthe.com/chongo/tech/comp/fnv/
constexpr std::uint64_t FNV_OFFSET = 14695981039346656037ULL;
constexpr std::uint64_t FNV_PRIME = 1099511628211ULL;

std::uint64_t fnvAdd(std::uint64_t hash, std::string_view bytes) {
    for (const char c : bytes) {
        hash ^= static_cast<unsigned char>(c);
        hash *= FNV_PRIME;
    }
    return hash;
}

std::string toHex(std::uint64_t value) {
    constexpr const char* DIGITS = "0123456789abcdef";
    std::string text(16, '0');
    for (int i = 15; i >= 0; --i) {
        text[static_cast<std::size_t>(i)] = DIGITS[value & 0xF];
        value >>= 4;
    }
    return text;
}

bool isHex16(const std::string& text) {
    return text.size() == 16 && std::all_of(text.begin(), text.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}

std::vector<std::string> split(const std::string& line, char separator) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream stream(line);
    while (std::getline(stream, field, separator)) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == separator) {
        fields.emplace_back();  // getline 不會回傳最後一個空欄位
    }
    return fields;
}

std::optional<common::User>& loggedIn() {
    static std::optional<common::User> user;
    return user;
}

}  // namespace

std::string normalizeStudentId(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) {
        return "";
    }
    const auto last = text.find_last_not_of(" \t\r");
    std::string id = text.substr(first, last - first + 1);
    for (char& c : id) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }
    return id;
}

bool isValidStudentId(const std::string& studentId) {
    const auto isDigit = [](char c) { return c >= '0' && c <= '9'; };
    const auto isUpper = [](char c) { return c >= 'A' && c <= 'Z'; };
    if (studentId.size() != 9 || !isUpper(studentId[0])) {
        return false;
    }
    // 字母｜入學年 2 位｜學系代碼 3 碼（可有字母，例如法律系 A01）｜流水號 3 位
    for (std::size_t i = 1; i < 9; ++i) {
        const bool codePart = i >= 3 && i <= 5;
        if (!isDigit(studentId[i]) && !(codePart && isUpper(studentId[i]))) {
            return false;
        }
    }
    return true;
}

bool isValidNickname(const std::string& nickname) {
    if (nickname.empty() || nickname.find_first_not_of(' ') == std::string::npos) {
        return false;
    }
    for (const char c : nickname) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == SEPARATOR || byte < 0x20 || byte == 0x7F) {
            return false;
        }
    }
    return ui::displayWidth(nickname) <= MAX_NICKNAME_WIDTH;
}

bool isValidPassword(const std::string& password) {
    if (password.size() < MIN_PASSWORD_LENGTH || password.size() > MAX_PASSWORD_LENGTH) {
        return false;
    }
    // 0x21～0x7E 是可見的 ASCII 字元（不含空白）
    return std::all_of(password.begin(), password.end(), [](char c) { return c >= 0x21 && c <= 0x7E; });
}

const std::vector<College>& colleges() {
    // 代碼是學號第 4～6 碼（台大學系代碼的前 3 碼，第 4 碼是分組，例如法律系 A011～A013 都是 A01）；
    // 註解是學系全名。只列大學部學系，不含院學士、學位學程和研究所。
    static const std::vector<College> list = {
        {"文學院",
         {
             {"101", "中文系"},  // 中國文學系（含國際學生學士班 1011）
             {"102", "外文系"},  // 外國語文學系
             {"103", "歷史系"},  // 歷史學系
             {"104", "哲學系"},  // 哲學系
             {"105", "人類系"},  // 人類學系
             {"106", "圖資系"},  // 圖書資訊學系
             {"107", "日文系"},  // 日本語文學系
             {"109", "戲劇系"},  // 戲劇學系
         }},
        {"理學院",
         {
             {"201", "數學系"},  // 數學系
             {"202", "物理系"},  // 物理學系
             {"203", "化學系"},  // 化學系
             {"204", "地質系"},  // 地質科學系
             {"207", "心理系"},  // 心理學系
             {"208", "地理系"},  // 地理環境資源學系
             {"209", "大氣系"},  // 大氣科學系
         }},
        {"社科院",
         {
             {"302", "政治系"},  // 政治學系（含三組 3021～3023）
             {"303", "經濟系"},  // 經濟學系
             {"305", "社會系"},  // 社會學系
             {"310", "社工系"},  // 社會工作學系
         }},
        {"醫學院",
         {
             {"401", "醫學系"},  // 醫學系
             {"402", "牙醫系"},  // 牙醫學系
             {"403", "藥學系"},  // 藥學系
             {"404", "醫技系"},  // 醫學檢驗暨生物技術學系
             {"406", "護理系"},  // 護理學系
             {"408", "物治系"},  // 物理治療學系（4080、4081）
             {"409", "職治系"},  // 職能治療學系
         }},
        {"工學院",
         {
             {"501", "土木系"},      // 土木工程學系
             {"502", "機械系"},      // 機械工程學系
             {"504", "化工系"},      // 化學工程學系
             {"505", "工科海洋系"},  // 工程科學及海洋工程學系
             {"507", "材料系"},      // 材料科學與工程學系
             {"508", "醫工系"},      // 醫學工程學系
         }},
        {"生農學院",
         {
             {"601", "農藝系"},  // 農藝學系
             {"602", "生工系"},  // 生物環境系統工程學系
             {"603", "農化系"},  // 農業化學系
             {"605", "森林系"},  // 森林環境暨資源學系
             {"606", "動科系"},  // 動物科學技術學系
             {"607", "農經系"},  // 農業經濟學系
             {"608", "園藝系"},  // 園藝暨景觀學系
             {"609", "獸醫系"},  // 獸醫學系
             {"610", "生傳系"},  // 生物產業傳播暨發展學系
             {"611", "生機系"},  // 生物機電工程學系
             {"612", "昆蟲系"},  // 昆蟲學系
             {"613", "植微系"},  // 植物病理與微生物學系
         }},
        {"管理學院",
         {
             {"701", "工管系"},  // 工商管理學系（含兩組 7011、7012）
             {"702", "會計系"},  // 會計學系
             {"703", "財金系"},  // 財務金融學系
             {"704", "國企系"},  // 國際企業學系
             {"705", "資管系"},  // 資訊管理學系
         }},
        {"公衛學院",
         {
             {"801", "公衛系"},  // 公共衛生學系
         }},
        {"電資學院",
         {
             {"901", "電機系"},  // 電機工程學系
             {"902", "資工系"},  // 資訊工程學系
         }},
        {"法律學院",
         {
             {"A01", "法律系"},  // 法律學系（含三組 A011～A013）
         }},
        {"生科院",
         {
             {"B01", "生科系"},  // 生命科學系
             {"B02", "生技系"},  // 生化科技學系
         }},
    };
    return list;
}

const std::vector<std::string>& departments() {
    static const std::vector<std::string> list = [] {
        std::vector<std::string> all;
        for (const auto& college : colleges()) {
            for (const auto& d : college.departments) {
                all.push_back(d.name);
            }
        }
        return all;
    }();
    return list;
}

bool isValidDepartment(const std::string& department) {
    const auto& list = departments();
    return std::find(list.begin(), list.end(), department) != list.end();
}

std::optional<std::string> departmentOf(const std::string& studentId) {
    if (!isValidStudentId(studentId)) {
        return std::nullopt;
    }
    const std::string code = studentId.substr(3, 3);
    for (const auto& college : colleges()) {
        for (const auto& d : college.departments) {
            if (d.code == code) {
                return d.name;
            }
        }
    }
    return std::nullopt;
}

std::string hashPassword(const std::string& password, const std::string& salt) {
    std::uint64_t hash = fnvAdd(fnvAdd(FNV_OFFSET, salt), password);
    // 重複計算很多次，讓暴力猜密碼變慢
    for (int i = 0; i < HASH_ROUNDS; ++i) {
        hash = fnvAdd(fnvAdd(fnvAdd(FNV_OFFSET, toHex(hash)), salt), password);
    }
    return toHex(hash);
}

std::string makeSalt() {
    std::random_device device;
    std::mt19937_64 engine(device());
    return toHex(engine());
}

int AccountStore::load(const std::filesystem::path& path) {
    path_ = path;
    accounts_.clear();

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        addDefaults();
        save();  // 存不進去也沒關係，示範帳號仍在記憶體裡可以用
        return 0;
    }

    std::ifstream file(path);
    int skipped = 0;
    while (const auto line = common::readLine(file)) {
        if (line->empty()) {
            continue;
        }
        const auto fields = split(*line, SEPARATOR);
        if (fields.size() != FIELD_COUNT) {
            ++skipped;
            continue;
        }
        Account a{{fields[0], fields[1], fields[2]}, fields[3], fields[4]};
        if (!isValidStudentId(a.user.studentId) || !isValidNickname(a.user.nickname) ||
            a.user.department.empty() || !isHex16(a.salt) || !isHex16(a.passwordHash) ||
            contains(a.user.studentId)) {
            ++skipped;
            continue;
        }
        accounts_.push_back(a);
    }
    return skipped;
}

bool AccountStore::save() const {
    if (path_.empty()) {
        return false;
    }
    std::error_code ec;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
    }
    std::ostringstream file;
    for (const auto& a : accounts_) {
        file << a.user.studentId << SEPARATOR << a.user.nickname << SEPARATOR << a.user.department << SEPARATOR
             << a.salt << SEPARATOR << a.passwordHash << '\n';
    }
    // 先寫暫存檔再整個換掉，另一個視窗不會讀到寫一半的檔
    return common::writeFileAtomically(path_, file.str());
}

void AccountStore::reloadLocked() {
    if (!path_.empty() && common::readFile(path_)) {
        load(path_);
    }
}

void AccountStore::refresh() {
    if (path_.empty()) {
        return;
    }
    if (const auto lock = common::FileLock::acquire(path_)) {
        reloadLocked();
    }
}

RegisterResult AccountStore::registerUser(const common::User& user, const std::string& password) {
    common::User u = user;
    u.studentId = normalizeStudentId(u.studentId);
    if (!isValidStudentId(u.studentId)) {
        return RegisterResult::InvalidStudentId;
    }
    // 兩個視窗同時註冊時：上鎖後重新讀檔，另一個視窗剛註冊的帳號不會被蓋掉，同一個學號也不會註冊兩次
    const auto lock = path_.empty() ? std::nullopt : common::FileLock::acquire(path_);
    if (!path_.empty() && !lock) {
        return RegisterResult::SaveFailed;
    }
    reloadLocked();
    if (contains(u.studentId)) {
        return RegisterResult::DuplicateStudentId;
    }
    if (!isValidNickname(u.nickname)) {
        return RegisterResult::InvalidNickname;
    }
    const auto department = departmentOf(u.studentId);
    if (!department) {
        return RegisterResult::InvalidDepartment;
    }
    u.department = *department;
    if (!isValidPassword(password)) {
        return RegisterResult::InvalidPassword;
    }
    const std::string salt = makeSalt();
    accounts_.push_back({u, salt, hashPassword(password, salt)});
    if (!save()) {
        accounts_.pop_back();
        return RegisterResult::SaveFailed;
    }
    return RegisterResult::Ok;
}

std::optional<common::User> AccountStore::login(const std::string& studentId, const std::string& password) const {
    const std::string id = normalizeStudentId(studentId);
    for (const auto& a : accounts_) {
        if (a.user.studentId == id) {
            if (a.passwordHash == hashPassword(password, a.salt)) {
                return a.user;
            }
            return std::nullopt;
        }
    }
    return std::nullopt;
}

std::optional<common::User> AccountStore::findUser(const std::string& studentId) const {
    const std::string id = normalizeStudentId(studentId);
    for (const auto& account : accounts_) {
        if (account.user.studentId == id) {
            return account.user;
        }
    }
    return std::nullopt;
}

bool AccountStore::contains(const std::string& studentId) const {
    const std::string id = normalizeStudentId(studentId);
    return std::any_of(accounts_.begin(), accounts_.end(),
                       [&id](const Account& a) { return a.user.studentId == id; });
}

void AccountStore::addDefaults() {
    // 示範帳號：學號 B12902001、密碼 demo1234（寫在 README，Demo 時可以直接登入）
    const std::string salt = makeSalt();
    accounts_.push_back({{"B12902001", "示範同學", "資工系"}, salt, hashPassword("demo1234", salt)});
}

std::optional<common::User> findUser(const std::filesystem::path& path, const std::string& studentId) {
    AccountStore store;
    store.load(path);
    return store.findUser(studentId);
}

const common::User* currentUser() { return loggedIn() ? &*loggedIn() : nullptr; }

void setCurrentUser(const common::User& user) { loggedIn() = user; }

void logout() { loggedIn().reset(); }

}  // namespace account
