#include "account/screen.h"

#include <functional>
#include <optional>
#include <ostream>
#include <string>

#include "common/input.h"
#include "ui/features.h"

namespace account {

namespace {

constexpr std::size_t BOX_WIDTH = 60;
constexpr std::size_t DEPT_PER_ROW = 5;
constexpr std::size_t DEPT_CELL_WIDTH = 14;  // 兩位數號碼加最長的「工科海洋系」寬 13
constexpr std::size_t COLLEGE_WIDTH = 10;    // 最長的「生農學院」寬 8

// 給畫面最上方顯示一次的訊息（例如「註冊成功」），顯示後清空
struct Notice {
    std::string text;
    const char* color = ui::color::GREEN;
};

void printBlock(ui::Io& io, const ui::Block& block) {
    for (const auto& line : block) {
        io.out << line << '\n';
    }
}

void printError(ui::Io& io, const std::string& text) { io.out << ui::paint(text, ui::color::RED) << '\n'; }

// 一直問到 check 回傳空字串（代表通過）為止。
// 直接按 Enter 代表取消，輸入結束（EOF）也算取消，兩者都回傳 nullopt。
std::optional<std::string> askUntil(ui::Io& io, const std::string& prompt,
                                    const std::function<std::string(const std::string&)>& check) {
    while (true) {
        const auto line = ui::readLine(io, prompt);
        if (!line || line->empty()) {
            return std::nullopt;
        }
        const std::string error = check(*line);
        if (error.empty()) {
            return line;
        }
        printError(io, error);
    }
}

std::string cancelHint() {
    return ui::paint(ui::t("（直接按 Enter 取消）", "(Press Enter to cancel)"), ui::color::GRAY);
}

void showTitle(ui::Io& io, const std::string& title) {
    ui::clearScreen(io.out);
    printBlock(io, ui::box({cancelHint()}, BOX_WIDTH, ui::color::LINE, title));
}

// 依學院分行列出學系，號碼跟 departments() 的順序一樣（從 1 開始）：
// 文學院    1 中文系      2 外文系      3 歷史系 ...
ui::Block departmentTable() {
    ui::Block rows;
    std::size_t number = 1;
    for (const auto& college : colleges()) {
        for (std::size_t i = 0; i < college.departments.size(); i += DEPT_PER_ROW) {
            // 同一個學院換行時，學院名稱只在第一行顯示
            std::string row = ui::padRight(i == 0 ? ui::paint(college.name, ui::color::GRAY) : "", COLLEGE_WIDTH);
            for (std::size_t j = i; j < college.departments.size() && j < i + DEPT_PER_ROW; ++j) {
                row += ui::padRight(ui::paint(std::to_string(number++), ui::color::KEY) + " " + college.departments[j],
                                    DEPT_CELL_WIDTH);
            }
            rows.push_back(row);
        }
    }
    return rows;
}

void doLogin(ui::Io& io, AccountStore& store, Notice& notice) {
    showTitle(io, "🔑 " + ui::t("登入", "Log in"));
    const auto id = askUntil(io, ui::t("學號 > ", "Student ID > "), [](const std::string&) { return std::string(); });
    if (!id) {
        return;
    }
    const auto password =
        askUntil(io, ui::t("密碼 > ", "Password > "), [](const std::string&) { return std::string(); });
    if (!password) {
        return;
    }
    if (const auto user = store.login(*id, *password)) {
        setCurrentUser(*user);
        notice = {ui::t("登入成功，歡迎回來！", "Logged in. Welcome back!"), ui::color::GREEN};
    } else {
        // 不說是學號還是密碼錯，避免別人用來猜哪些學號有註冊
        notice = {ui::t("學號或密碼錯誤。", "Wrong student ID or password."), ui::color::RED};
    }
}

void doRegister(ui::Io& io, AccountStore& store, Notice& notice) {
    showTitle(io, "📝 " + ui::t("註冊新帳號", "Sign up"));

    const auto id = askUntil(io, ui::t("學號（例如 B12902001）> ", "Student ID (e.g. B12902001) > "),
                             [&store](const std::string& text) {
                                 const std::string normalized = normalizeStudentId(text);
                                 if (!isValidStudentId(normalized)) {
                                     return ui::t("學號格式是 1 個英文字母加 8 位數字，請再輸入一次。",
                                                  "A student ID is 1 letter + 8 digits. Please try again.");
                                 }
                                 if (store.contains(normalized)) {
                                     return ui::t("這個學號已經註冊過了，請直接登入。",
                                                  "This student ID is already registered. Please log in.");
                                 }
                                 return std::string();
                             });
    if (!id) {
        return;
    }

    const auto nickname = askUntil(io, ui::t("暱稱 > ", "Nickname > "), [](const std::string& text) {
        if (!isValidNickname(text)) {
            return ui::t("暱稱不可空白、不可含「|」，最多 8 個中文字或 16 個英文字。",
                         "Nickname can't be blank or contain '|', max 16 letters (8 CJK).");
        }
        return std::string();
    });
    if (!nickname) {
        return;
    }

    printBlock(io, departmentTable());
    const auto deptCount = static_cast<int>(departments().size());
    const auto deptChoice =
        askUntil(io, ui::t("系所號碼 > ", "Department number > "), [deptCount](const std::string& text) {
            const auto n = common::parseInt(text);
            if (!n || *n < 1 || *n > deptCount) {
                return ui::t("請輸入 1 到 ", "Please enter 1 to ") + std::to_string(deptCount) +
                       ui::t(" 之間的號碼。", ".");
            }
            return std::string();
        });
    if (!deptChoice) {
        return;
    }
    const std::string department = departments()[static_cast<std::size_t>(*common::parseInt(*deptChoice) - 1)];

    // 標準函式庫沒辦法隱藏輸入的字（需要作業系統 API），所以先提醒使用者
    io.out << ui::paint(ui::t("注意：輸入密碼時字會顯示在畫面上。", "Note: your password will be visible as you type."),
                        ui::color::YELLOW)
           << '\n';
    std::optional<std::string> password;
    while (!password) {
        password = askUntil(io, ui::t("密碼（6～32 個英數或符號）> ", "Password (6-32 letters/digits/symbols) > "),
                            [](const std::string& text) {
                                if (!isValidPassword(text)) {
                                    return ui::t("密碼要 6～32 個字元，只能用英文、數字和符號，不能有空白。",
                                                 "Use 6-32 letters, digits or symbols, no spaces.");
                                }
                                return std::string();
                            });
        if (!password) {
            return;
        }
        const auto again = ui::readLine(io, ui::t("再輸入一次密碼 > ", "Confirm password > "));
        if (!again) {
            return;
        }
        if (*again != *password) {
            printError(io, ui::t("兩次輸入的密碼不一樣，請重新設定。", "Passwords don't match. Please try again."));
            password.reset();
        }
    }

    const common::User user{*id, *nickname, department};
    switch (store.registerUser(user, *password)) {
        case RegisterResult::Ok:
            setCurrentUser(*store.login(*id, *password));
            notice = {ui::t("註冊成功，已經幫你登入！", "Signed up and logged in!"), ui::color::GREEN};
            return;
        case RegisterResult::SaveFailed:
            notice = {ui::t("無法寫入帳號資料檔，帳號沒有建立，請稍後再試。",
                            "Couldn't save the account file. Account not created."),
                      ui::color::RED};
            return;
        default:
            // 上面每一欄都檢查過，正常不會到這裡；保險起見還是提示
            notice = {ui::t("資料格式有誤，帳號沒有建立。", "Invalid data. Account not created."), ui::color::RED};
            return;
    }
}

ui::Block renderAccount(ui::Hotkeys& keys, AccountStore& store, Notice& notice) {
    ui::Block content;
    if (!notice.text.empty()) {
        content.push_back(ui::paint(notice.text, notice.color));
        content.push_back("");
        notice.text.clear();
    }
    if (const common::User* user = currentUser()) {
        content.push_back("👋 " + ui::t("嗨，", "Hi, ") + ui::paint(user->nickname, ui::color::BOLD));
        content.push_back(ui::paint(ui::t("學號  ", "ID    "), ui::color::GRAY) + user->studentId);
        content.push_back(ui::paint(ui::t("系所  ", "Dept  "), ui::color::GRAY) + user->department);
        content.push_back("");
        // 前台一定要登入才進得來，所以這裡不放登出按鈕；跟後台一樣，離開前台就自動登出
        content.push_back(ui::paint(ui::t("回到開始畫面（在首頁按 0）就會自動登出。",
                                          "Go back to the start screen (0 on home) to log out."),
                                    ui::color::GRAY));
    } else {
        content.push_back(ui::paint(ui::t("還沒登入", "Not logged in"), ui::color::GRAY));
        content.push_back("");
        content.push_back(keys.add([&store, &notice](ui::Io& in) { doLogin(in, store, notice); }) + " 🔑 " +
                          ui::t("登入", "Log in"));
        content.push_back(keys.add([&store, &notice](ui::Io& in) { doRegister(in, store, notice); }) + " 📝 " +
                          ui::t("註冊新帳號", "Sign up"));
    }
    return ui::box(content, BOX_WIDTH, ui::color::LINE, "👤 " + ui::t("帳號", "Account"));
}

}  // namespace

void runAccountScreen(ui::Io& io, AccountStore& store) {
    Notice notice;
    ui::runScreen(io, [&](ui::Hotkeys& keys) { return renderAccount(keys, store, notice); });
}

bool runLoginGate(ui::Io& io, AccountStore& store) {
    Notice notice;
    while (currentUser() == nullptr) {
        ui::clearScreen(io.out);
        ui::Block content;
        if (!notice.text.empty()) {
            content.push_back(ui::paint(notice.text, notice.color));
            content.push_back("");
            notice.text.clear();
        }
        content.push_back(ui::t("請先登入學生帳號，才能使用前台點餐。", "Please log in with your student account first."));
        content.push_back("");
        content.push_back(ui::paint("1", ui::color::KEY) + " 🔑 " + ui::t("登入", "Log in"));
        content.push_back(ui::paint("2", ui::color::KEY) + " 📝 " + ui::t("註冊新帳號", "Sign up"));
        content.push_back(ui::paint("0", ui::color::KEY) + " " + ui::t("返回", "Back"));
        printBlock(io, ui::box(content, BOX_WIDTH, ui::color::LINE, "👤 " + ui::t("顧客登入", "Customer login")));

        // 輸入結束（EOF）當作返回，避免無限迴圈
        const auto line = ui::readLine(io, ui::t("輸入號碼後按 Enter > ", "Enter a number > "));
        if (!line) {
            return false;
        }
        const auto choice = common::parseInt(*line);
        if (choice && *choice == 0) {
            return false;
        }
        if (choice && *choice == 1) {
            doLogin(io, store, notice);
        } else if (choice && *choice == 2) {
            doRegister(io, store, notice);
        } else {
            notice = {ui::t("請輸入 0、1 或 2。", "Please enter 0, 1 or 2."), ui::color::RED};
        }
    }
    return true;
}

void registerAccountFeature(const std::filesystem::path& path) {
    // 帳號畫面和前台登入共用同一份資料，第一次用到才讀檔
    const auto loadedStore = [path]() -> AccountStore& {
        static AccountStore store;
        static bool loaded = false;
        if (!loaded) {
            store.load(path);
            loaded = true;
        }
        return store;
    };
    ui::registerFeature(ui::Feature::Register, [loadedStore](ui::Io& io) { runAccountScreen(io, loadedStore()); });
    ui::setFrontendAccessHandlers([loadedStore](ui::Io& io) { return runLoginGate(io, loadedStore()); },
                                  [] { logout(); });
}

}  // namespace account
