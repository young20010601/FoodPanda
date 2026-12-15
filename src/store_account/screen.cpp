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
    io.out << prompt;
    const auto line = common::readLine(io.in);
    if (!line || *line == "0") {
        return std::nullopt;
    }
    return line;
}

std::optional<int> readChoice(ui::Io& io, const std::string& prompt, int min, int max) {
    while (true) {
        io.out << prompt;
        const auto line = common::readLine(io.in);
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
            io.out << ui::t("密碼（輸入 0 重輸帳號）：", "Password (0 to re-enter username): ");
            const auto password = common::readLine(io.in);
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

bool doCreateAccount(ui::Io& io, StoreAccountStore& store, std::string& notice) {
    const auto unclaimed = store.unclaimedStores();
    if (unclaimed.empty()) {
        notice = ui::t("所有店家都已設定帳號。", "All stores already have accounts.");
        return false;
    }

    ui::Block lines = {ui::t("選擇尚未設定帳號的店家：", "Choose a store without an account:")};
    for (std::size_t i = 0; i < unclaimed.size(); ++i) {
        lines.push_back(std::to_string(i + 1) + ". " + unclaimed[i]->name);
    }
    lines.push_back(ui::t("輸入 0 返回。", "Enter 0 to go back."));
    showScreen(io, lines, ui::t("建立店家帳號", "Create store account"));

    const auto choice = readChoice(io, ui::t("店家編號：", "Store number: "), 0, static_cast<int>(unclaimed.size()));
    if (!choice || *choice == 0) {
        return false;
    }
    const common::Store& selected = *unclaimed[static_cast<std::size_t>(*choice - 1)];

    const auto username = readText(io, ui::t("設定帳號（輸入 0 取消）：", "Set username (0 to cancel): "));
    if (!username) {
        return false;
    }
    io.out << ui::paint(ui::t("密碼輸入會顯示在終端機。", "Password input is visible in the terminal."),
                        ui::color::YELLOW)
           << '\n';
    const auto password = readText(io, ui::t("設定密碼（輸入 0 取消）：", "Set password (0 to cancel): "));
    if (!password) {
        return false;
    }
    const auto confirmation =
        readText(io, ui::t("再次輸入密碼（輸入 0 取消）：", "Confirm password (0 to cancel): "));
    if (!confirmation) {
        return false;
    }
    if (*password != *confirmation) {
        notice = ui::t("兩次輸入的密碼不一致。", "The passwords do not match.");
        return false;
    }

    const Result result = store.createAccount(selected.id, *username, *password);
    if (result != Result::Ok) {
        notice = resultMessage(result);
        return false;
    }
    loggedInStoreId() = selected.id;
    ui::setBackendStoreName(selected.name);
    notice.clear();
    return true;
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
        store.refresh();  // 每次回到這個選單都重新讀檔，尚未認領的店家數跟著另一個視窗更新
        const auto unclaimed = store.unclaimedStores();
        ui::Block lines = {
            ui::t("請先登入店家帳號，或建立尚未認領店家的帳號。", "Log in or create an account for an unclaimed store."),
            "",
            "1. " + ui::t("登入", "Log in"),
            "2. " + ui::t("建立店家帳號", "Create store account") + " (" + std::to_string(unclaimed.size()) + ")",
            "0. " + ui::t("返回", "Back"),
        };
        if (!notice.empty()) {
            lines.push_back("");
            lines.push_back(ui::paint(notice, ui::color::RED));
        }
        showScreen(io, lines, ui::t("店家登入", "Store login"));
        const auto choice = readChoice(io, ui::t("請選擇：", "Choose: "), 0, 2);
        if (!choice || *choice == 0) {
            return false;
        }
        notice.clear();
        if (*choice == 1) {
            if (doLogin(io, store)) {
                return true;
            }
        } else if (doCreateAccount(io, store, notice)) {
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
