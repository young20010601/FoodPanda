#include "store_account/screen.h"

#include <memory>
#include <string>
#include <utility>

#include "account/account.h"
#include "common/input.h"
#include "common/safe_file.h"
#include "menu/screen.h"
#include "ui/app.h"
#include "ui/features.h"

namespace store_account {

namespace {

// 框跟畫面一樣寬（全螢幕時跟著視窗寬度）
std::size_t boxWidth() { return ui::screenWidth(); }

std::optional<int>& loggedInStoreId() {
    static std::optional<int> storeId;
    return storeId;
}

struct Runtime {
    explicit Runtime(const menu::StoreCatalog& catalog) : store(catalog) {}

    StoreAccountStore store;
    bool loaded = false;
    std::string loadError;
    std::string notice;
};

void showScreen(ui::Io& io, const ui::Block& lines, const std::string& title) {
    ui::clearScreen(io.out);
    for (const auto& line : ui::box(lines, boxWidth(), ui::color::LINE, title)) {
        io.out << line << '\n';
    }
}

std::optional<std::string> readText(ui::Io& io, const std::string& prompt) {
    const auto line = ui::readLine(io, prompt);
    if (!line || *line == "0") {
        return std::nullopt;
    }
    return line;
}

std::optional<int> readChoice(ui::Io& io, const std::string& prompt, int min, int max) {
    while (true) {
        const auto line = ui::readLine(io, prompt);
        if (!line) {
            return std::nullopt;
        }
        const auto choice = common::parseInt(*line);
        if (choice && *choice >= min && *choice <= max) {
            return choice;
        }
        io.out << ui::paint(ui::t("請輸入有效的數字。", "Enter a valid number."), ui::color::RED) << '\n';
    }
}

bool doLogin(ui::Io& io, StoreAccountStore& store) {
    while (true) {
        const auto username = readText(io, ui::t("帳號（輸入 0 返回）：", "Username (0 to go back): "));
        if (!username) {
            return false;
        }
        if (!isValidUsername(*username)) {
            io.out << ui::paint(resultMessage(Result::InvalidUsername), ui::color::RED) << '\n';
            continue;
        }
        if (!store.hasUsername(*username)) {
            io.out << ui::paint(ui::t("查無此帳號，請重新輸入。", "Username not found. Please try again."),
                                ui::color::RED)
                   << '\n';
            continue;
        }

        io.out << ui::paint(ui::t("密碼輸入會顯示在終端機。", "Password input is visible in the terminal."),
                            ui::color::YELLOW)
               << '\n';
        while (true) {
            const auto password = ui::readLine(io, ui::t("密碼（輸入 0 重輸帳號）：", "Password (0 to re-enter username): "));
            if (!password) {
                return false;
            }
            if (*password == "0") {
                break;
            }
            store.refresh();  // 另一個後台視窗剛建立的帳號也能登入
            const auto storeId = store.login(*username, *password);
            if (!storeId) {
                const std::string error =
                    account::isValidPassword(*password)
                        ? ui::t("密碼錯誤，請重新輸入。", "Incorrect password. Please try again.")
                        : resultMessage(Result::InvalidPassword);
                io.out << ui::paint(error, ui::color::RED) << '\n';
                continue;
            }
            loggedInStoreId() = *storeId;
            if (const common::Store* current = currentStore()) {
                ui::setBackendStoreName(current->name);
            }
            return true;
        }
    }
}

void showLoadFailure(ui::Io& io, const std::string& error) {
    showScreen(io, {ui::paint(error, ui::color::RED)}, ui::t("店家登入", "Store login"));
    ui::readLine(io, ui::t("按 Enter 返回 > ", "Press Enter to go back > "));
}

}  // namespace

std::optional<int> currentStoreId() { return loggedInStoreId(); }

const common::Store* currentStore() {
    if (!loggedInStoreId()) {
        return nullptr;
    }
    return menu::catalog().findStore(*loggedInStoreId());
}

void logout() {
    loggedInStoreId().reset();
    ui::setBackendStoreName("");
}

bool runStoreAccountScreen(ui::Io& io, StoreAccountStore& store, const std::string& initialNotice) {
    if (currentStore() != nullptr) {
        return true;
    }
    loggedInStoreId().reset();
    std::string notice = initialNotice;
    while (true) {
        ui::Block lines = {
            ui::t("請先登入店家帳號（每家店的帳號由系統預先建立）。",
                  "Log in with your store account (accounts are pre-created for every store)."),
            "",
            "1. " + ui::t("登入", "Log in"),
            "0. " + ui::t("返回", "Back"),
        };
        if (!notice.empty()) {
            lines.push_back("");
            lines.push_back(ui::paint(notice, ui::color::RED));
        }
        showScreen(io, lines, ui::t("店家登入", "Store login"));
        const auto choice = readChoice(io, ui::t("請選擇：", "Choose: "), 0, 1);
        if (!choice || *choice == 0) {
            return false;
        }
        notice.clear();
        if (doLogin(io, store)) {
            return true;
        }
    }
}

void registerStoreAccountFeature(const std::filesystem::path& path) {
    const auto runtime = std::make_shared<Runtime>(menu::catalog());
    ui::setBackendAccessHandlers(
        [runtime, path](ui::Io& io) {
            if (!runtime->loaded) {
                int skippedRows = 0;
                bool loaded = false;
                {
                    const auto lock = common::FileLock::acquire(path);  // 另一個視窗正在存檔時，等它存完再讀
                    loaded = runtime->store.load(path, skippedRows, runtime->loadError);
                }
                if (!loaded) {
                    showLoadFailure(io, runtime->loadError);
                    return false;
                }
                if (runtime->store.addDefaultAccounts() < 0) {
                    runtime->notice = ui::t("預設店家帳號無法儲存，請檢查資料檔。", "Could not save the default store accounts.");
                }
                runtime->loaded = true;
                if (skippedRows > 0) {
                    runtime->notice = ui::t("已略過格式錯誤的帳號資料：", "Skipped malformed account rows: ") +
                                      std::to_string(skippedRows);
                }
            }
            const std::string notice = runtime->notice;
            runtime->notice.clear();
            return runStoreAccountScreen(io, runtime->store, notice);
        },
        [] { logout(); });
}

}  // namespace store_account
