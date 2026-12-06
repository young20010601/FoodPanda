#include "account/account.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <random>
#include <sstream>
#include <string_view>
#include <system_error>

#include "common/input.h"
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
    if (studentId.size() != 9 || studentId[0] < 'A' || studentId[0] > 'Z') {
        return false;
    }
    return std::all_of(studentId.begin() + 1, studentId.end(), [](char c) { return c >= '0' && c <= '9'; });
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
    // 註解是學系全名；只列大學部學系，不含研究所與學位學程
    static const std::vector<College> list = {
        {"文學院",
         {
             "中文系",  // 中國文學系
             "外文系",  // 外國語文學系
             "歷史系",  // 歷史學系
             "哲學系",  // 哲學系
             "人類系",  // 人類學系
             "圖資系",  // 圖書資訊學系
             "日文系",  // 日本語文學系
             "戲劇系",  // 戲劇學系
         }},
        {"理學院",
         {
             "數學系",  // 數學系
             "物理系",  // 物理學系
             "化學系",  // 化學系
             "地質系",  // 地質科學系
             "心理系",  // 心理學系
             "地理系",  // 地理環境資源學系
             "大氣系",  // 大氣科學系
         }},
        {"社科院",
         {
             "政治系",  // 政治學系
             "經濟系",  // 經濟學系
             "社會系",  // 社會學系
             "社工系",  // 社會工作學系
         }},
        {"醫學院",
         {
             "醫學系",  // 醫學系
             "牙醫系",  // 牙醫學系
             "藥學系",  // 藥學系
             "醫技系",  // 醫學檢驗暨生物技術學系
             "護理系",  // 護理學系
             "物治系",  // 物理治療學系
             "職治系",  // 職能治療學系
         }},
        {"工學院",
         {
             "土木系",      // 土木工程學系
             "機械系",      // 機械工程學系
             "化工系",      // 化學工程學系
             "工科海洋系",  // 工程科學及海洋工程學系
             "材料系",      // 材料科學與工程學系
         }},
        {"生農學院",
         {
             "農藝系",  // 農藝學系
             "生工系",  // 生物環境系統工程學系
             "農化系",  // 農業化學系
             "森林系",  // 森林環境暨資源學系
             "動科系",  // 動物科學技術學系
             "農經系",  // 農業經濟學系
             "園藝系",  // 園藝暨景觀學系
             "獸醫系",  // 獸醫學系
             "生傳系",  // 生物產業傳播暨發展學系
             "生機系",  // 生物機電工程學系
             "昆蟲系",  // 昆蟲學系
             "植微系",  // 植物病理與微生物學系
         }},
        {"管理學院",
         {
             "工管系",  // 工商管理學系
             "會計系",  // 會計學系
             "財金系",  // 財務金融學系
             "國企系",  // 國際企業學系
             "資管系",  // 資訊管理學系
         }},
        {"公衛學院",
         {
             "公衛系",  // 公共衛生學系
         }},
        {"電資學院",
         {
             "電機系",  // 電機工程學系
             "資工系",  // 資訊工程學系
         }},
        {"法律學院",
         {
             "法律系",  // 法律學系
         }},
        {"生科院",
         {
             "生科系",  // 生命科學系
             "生技系",  // 生化科技學系
         }},
    };
    return list;
}

const std::vector<std::string>& departments() {
    static const std::vector<std::string> list = [] {
        std::vector<std::string> all;
        for (const auto& college : colleges()) {
            all.insert(all.end(), college.departments.begin(), college.departments.end());
        }
        return all;
    }();
    return list;
}

bool isValidDepartment(const std::string& department) {
    const auto& list = departments();
    return std::find(list.begin(), list.end(), department) != list.end();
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
    std::ofstream file(path_);
    if (!file) {
        return false;
    }
    for (const auto& a : accounts_) {
        file << a.user.studentId << SEPARATOR << a.user.nickname << SEPARATOR << a.user.department << SEPARATOR
             << a.salt << SEPARATOR << a.passwordHash << '\n';
    }
    return static_cast<bool>(file);
}

RegisterResult AccountStore::registerUser(const common::User& user, const std::string& password) {
    common::User u = user;
    u.studentId = normalizeStudentId(u.studentId);
    if (!isValidStudentId(u.studentId)) {
        return RegisterResult::InvalidStudentId;
    }
    if (contains(u.studentId)) {
        return RegisterResult::DuplicateStudentId;
    }
    if (!isValidNickname(u.nickname)) {
        return RegisterResult::InvalidNickname;
    }
    if (!isValidDepartment(u.department)) {
        return RegisterResult::InvalidDepartment;
    }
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

const common::User* currentUser() { return loggedIn() ? &*loggedIn() : nullptr; }

void setCurrentUser(const common::User& user) { loggedIn() = user; }

void logout() { loggedIn().reset(); }

}  // namespace account
