#ifndef ACCOUNT_ACCOUNT_H
#define ACCOUNT_ACCOUNT_H

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "common/user.h"

namespace account {

// 帳號資料檔的預設位置（相對於執行程式時所在的資料夾）
inline const std::filesystem::path DEFAULT_PATH = "data/accounts.txt";

constexpr std::size_t MIN_PASSWORD_LENGTH = 6;
constexpr std::size_t MAX_PASSWORD_LENGTH = 32;
constexpr std::size_t MAX_NICKNAME_WIDTH = 16;  // 顯示寬度，中文一個字算 2

// ── 格式檢查 ──

// 學號去掉前後空白、英文字母轉大寫，例如 " b12902001 " → "B12902001"
std::string normalizeStudentId(const std::string& text);
// 台大學號格式（請先 normalizeStudentId）：1 個英文字母 + 2 位入學年 + 3 碼學系代碼 + 3 位流水號，
// 例如 B10611018 是 110 學年入學、學系代碼 611（生機系）。學系代碼可以有英文字母，例如法律系是 A01。
bool isValidStudentId(const std::string& studentId);
// 暱稱：不可空白、不可含 '|'（資料檔的分隔符號）或控制字元、顯示寬度不超過 MAX_NICKNAME_WIDTH
bool isValidNickname(const std::string& nickname);
// 密碼：長度 MIN～MAX、只能用可見的 ASCII 字元（英數與符號，不含空白）
bool isValidPassword(const std::string& password);

// 一個大學部學系
struct Department {
    std::string code;  // 學號第 4～6 碼，也就是台大學系代碼的前 3 碼，例如生機系 6110 → "611"
    std::string name;  // 簡稱，例如「生物機電工程學系」寫成「生機系」
};
// 一個學院和底下的大學部學系
struct College {
    std::string name;  // 學院簡稱，例如「生農學院」
    std::vector<Department> departments;
};
// 台大各學院與大學部學系，依學校的學院順序排列
const std::vector<College>& colleges();
// 所有學系名稱依 colleges() 的順序攤平成一份清單；系所排行榜請用同一份名稱
const std::vector<std::string>& departments();
bool isValidDepartment(const std::string& department);
// 從學號的學系代碼查出學系名稱，例如 "B10611018" → "生機系"；格式不對或代碼不在清單裡回傳 nullopt
std::optional<std::string> departmentOf(const std::string& studentId);

// ── 密碼雜湊 ──

// 回傳 16 個十六進位字元的雜湊值。同樣的密碼和 salt 一定得到同樣結果。
// 這是自己實作的 FNV-1a 加上多次迭代，只是「檔案裡不存明碼」的基本保護，不是業界等級的加密。
std::string hashPassword(const std::string& password, const std::string& salt);
// 隨機產生 16 個十六進位字元的 salt
std::string makeSalt();

// ── 帳號資料 ──

enum class RegisterResult {
    Ok,
    InvalidStudentId,
    DuplicateStudentId,
    InvalidNickname,
    InvalidDepartment,  // 學號的學系代碼查不到台大大學部學系
    InvalidPassword,
    SaveFailed,  // 格式都對，但寫不進資料檔；帳號不會建立
};

class AccountStore {
public:
    // 從檔案讀入所有帳號。檔案不存在時建立含示範帳號的預設檔案。
    // 格式錯誤的行會略過；回傳略過的行數。
    int load(const std::filesystem::path& path);
    // 寫回 load 時的檔案（原子寫入）；寫不進去回傳 false
    bool save() const;
    // 在鎖內重新讀檔（另一個視窗剛註冊的帳號）；搶不到鎖或讀不到時沿用手上的資料。登入前呼叫
    void refresh();

    // 註冊新帳號，studentId 會先 normalizeStudentId；先上鎖、重新讀檔再檢查學號有沒有重複，成功時立刻寫入檔案。
    // 搶不到鎖時回傳 SaveFailed，帳號不會建立。
    // 系所一律用 departmentOf(學號) 查出來的，user.department 傳什麼都不會用到。
    RegisterResult registerUser(const common::User& user, const std::string& password);
    // 學號和密碼都對才回傳使用者資料
    std::optional<common::User> login(const std::string& studentId, const std::string& password) const;
    std::optional<common::User> findUser(const std::string& studentId) const;

    bool contains(const std::string& studentId) const;
    std::size_t size() const { return accounts_.size(); }

private:
    struct Account {
        common::User user;
        std::string salt;
        std::string passwordHash;
    };

    void addDefaults();
    // 呼叫前要先拿到鎖：讀得到檔案才重新讀，讀不到就保留記憶體資料（否則接著存檔會把其他帳號洗掉）
    void reloadLocked();

    std::filesystem::path path_;
    std::vector<Account> accounts_;
};

// 依學號從指定帳號檔查詢暱稱等使用者資料；檔案不存在時沿用 AccountStore 的預設帳號。
std::optional<common::User> findUser(const std::filesystem::path& path, const std::string& studentId);

// ── 目前登入的使用者（程式關閉就會登出，不存檔）──

// 沒有人登入時回傳 nullptr。購物車、訂單等模組用這個知道現在是誰。
const common::User* currentUser();
void setCurrentUser(const common::User& user);
void logout();

}  // namespace account

#endif
