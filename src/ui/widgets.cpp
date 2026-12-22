#include "ui/widgets.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <istream>
#include <ostream>
#include <thread>
#include <utility>

#include "common/input.h"
#include "common/safe_file.h"

namespace ui {

namespace {

Lang currentLang = Lang::Zh;
constexpr int TAIPEI_UTC_OFFSET_HOURS = 8;  // 台灣沒有日光節約時間，跟 schedule::nowTaipei 一樣固定加 8 小時

// 判斷 Unicode 碼位是不是全形（佔兩格）
// 出處：範圍參考 Unicode UAX #11 East Asian Width 與 Markus Kuhn 的 wcwidth.c
// （https://www.unicode.org/reports/tr11/ 、https://www.cl.cam.ac.uk/~mgk25/ucs/wcwidth.c），
// emoji 碼位是本組依終端機實際顯示補上的
bool isWide(std::uint32_t cp) {
    return (cp >= 0x1100 && cp <= 0x115F) || cp == 0x23F0 || cp == 0x2615 || cp == 0x26A1 ||
           (cp >= 0x2795 && cp <= 0x2797) ||  // ➕➖➗：emoji 樣式，終端機畫成 2 格
           cp == 0x2B50 || (cp >= 0x2E80 && cp <= 0xA4CF) || (cp >= 0xAC00 && cp <= 0xD7A3) ||
           (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE4F) ||
           (cp >= 0xFF00 && cp <= 0xFF60) || (cp >= 0xFFE0 && cp <= 0xFFE6) ||
           (cp >= 0x1F300 && cp <= 0x1FAFF) || (cp >= 0x20000 && cp <= 0x3FFFD);
}

// 解出 text[i] 開始的一個 UTF-8 字元，回傳碼位並把 len 設成位元組數
std::uint32_t decode(std::string_view text, std::size_t i, std::size_t& len) {
    const auto byte = static_cast<unsigned char>(text[i]);
    std::uint32_t cp = byte;
    len = 1;
    if (byte >= 0xF0) {
        cp = byte & 0x07;
        len = 4;
    } else if (byte >= 0xE0) {
        cp = byte & 0x0F;
        len = 3;
    } else if (byte >= 0xC0) {
        cp = byte & 0x1F;
        len = 2;
    }
    for (std::size_t k = 1; k < len && i + k < text.size(); ++k) {
        cp = (cp << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
    }
    return cp;
}

std::size_t charWidth(std::uint32_t cp) {
    if (cp < 0x20 || cp == 0x7F) {
        return 0;
    }
    return isWide(cp) ? 2 : 1;
}

// 接在前一個字（寬 prev 格）後面的 cp 要多算幾格。
// U+FE0F 會把前一個 1 格的符號變成 2 格的 emoji（例如 ✍️），所以補 1 格；前一個本來就 2 格時不用補
std::size_t widthAfter(std::uint32_t cp, std::size_t prev) {
    if (cp == 0xFE0F) {
        return prev == 1 ? 1 : 0;
    }
    return charWidth(cp);
}

std::string repeat(const std::string& piece, std::size_t count) {
    std::string result;
    for (std::size_t i = 0; i < count; ++i) {
        result += piece;
    }
    return result;
}

}  // namespace

void setLang(Lang lang) { currentLang = lang; }

Lang lang() { return currentLang; }

std::string t(const std::string& zh, const std::string& en) {
    return currentLang == Lang::Zh ? zh : en;
}

std::string paint(const std::string& text, const char* code) {
    return std::string(code) + text + color::RESET;
}

// 先設定白底再清畫面，終端機會用目前的背景色填滿整個畫面；
// 清畫面照 AGENTS.md 規定用 \x1b[2J\x1b[3J\x1b[H：
//   \x1b[2J 清除畫面、\x1b[3J 清除捲動紀錄、\x1b[H 游標移到左上角。
// 加 3J 是因為有些終端機（例如 Windows 的 VS Code 終端機）收到 2J 時會把舊畫面捲進捲動紀錄，
// 往上捲還看得到上一頁；一併清掉捲動紀錄，畫面才真的換成新的一頁

namespace {
// 清過幾次畫面：runScreen 用它判斷動作有沒有換到別的畫面（有的話回來時要播轉場）
unsigned long clearCount = 0;
// 前台／後台首頁（runHome）執行中：此時「~」才會回首頁
int homeDepth = 0;
// 目前最內層的 runScreen 是不是首頁本身（首頁不顯示「~ 回首頁」）
bool drawingHome = false;

// 整行去掉前後空白後剛好是「~」
bool isGoHome(const std::string& line) {
    const auto first = line.find_first_not_of(" \t");
    return first != std::string::npos && line.substr(first, line.find_last_not_of(" \t") - first + 1) == "~";
}

// 首頁裡的提示前面加上灰色「~ 回首頁」
std::string withHomeHint(const std::string& prompt) {
    if (homeDepth == 0 || prompt.empty()) {
        return prompt;
    }
    return paint(t("~ 回首頁", "~ Home"), color::GRAY) + "  " + prompt;
}

std::vector<std::function<void()>>& dataRefreshers() {
    static std::vector<std::function<void()>> refreshers;
    return refreshers;
}
}  // namespace

void addDataRefresher(std::function<void()> refresher) { dataRefreshers().push_back(std::move(refresher)); }

void refreshData() {
    for (const auto& refresh : dataRefreshers()) {
        refresh();
    }
}

void clearScreen(std::ostream& out) {
    ++clearCount;
    out << color::BASE << "\x1b[2J\x1b[3J\x1b[H";
}

// 離開程式：先恢復終端機原本的顏色，再用跟 clearScreen 一樣的序列清畫面和捲動紀錄
void restoreTerminal(std::ostream& out) { out << "\x1b[0m\x1b[2J\x1b[3J\x1b[H"; }

std::size_t displayWidth(std::string_view text) {
    std::size_t width = 0;
    std::size_t prev = 0;  // 前一個字的寬度（給 U+FE0F 判斷）
    std::size_t i = 0;
    while (i < text.size()) {
        // 跳過 ANSI 跳脫序列：ESC [ ... 字母
        if (text[i] == '\x1b' && i + 1 < text.size() && text[i + 1] == '[') {
            i += 2;
            while (i < text.size() && !std::isalpha(static_cast<unsigned char>(text[i]))) {
                ++i;
            }
            ++i;
            continue;
        }
        std::size_t len = 1;
        prev = widthAfter(decode(text, i, len), prev);
        width += prev;
        i += len;
    }
    return width;
}

std::string padRight(const std::string& text, std::size_t width) {
    const std::size_t current = displayWidth(text);
    return current >= width ? text : text + std::string(width - current, ' ');
}

std::string center(const std::string& text, std::size_t width) {
    const std::size_t current = displayWidth(text);
    if (current >= width) {
        return text;
    }
    const std::size_t left = (width - current) / 2;
    return std::string(left, ' ') + text + std::string(width - current - left, ' ');
}

std::string fit(const std::string& text, std::size_t width) {
    if (displayWidth(text) <= width) {
        return text;
    }
    std::string result;
    std::size_t used = 0;
    std::size_t i = 0;
    std::size_t prev = 0;
    while (i < text.size()) {
        std::size_t len = 1;
        const std::size_t w = widthAfter(decode(text, i, len), prev);
        if (used + w + 1 > width) {  // 留 1 格給「…」
            break;
        }
        result.append(text, i, len);
        used += w;
        prev = w;
        i += len;
    }
    return result + "…";
}

std::string fitColored(const std::string& text, std::size_t width) {
    if (displayWidth(text) <= width) {
        return text;
    }
    std::string result;
    std::size_t used = 0;
    std::size_t i = 0;
    std::size_t prev = 0;
    while (i < text.size()) {
        if (text[i] == '\x1b' && i + 1 < text.size() && text[i + 1] == '[') {
            // 顏色碼照抄（跟 displayWidth 一樣跳到字母為止）
            std::size_t end = i + 2;
            while (end < text.size() && !std::isalpha(static_cast<unsigned char>(text[end]))) {
                ++end;
            }
            end = std::min(end + 1, text.size());
            result.append(text, i, end - i);
            i = end;
            continue;
        }
        std::size_t len = 1;
        const std::size_t w = widthAfter(decode(text, i, len), prev);
        if (used + w + 1 > width) {  // 留 1 格給「…」
            break;
        }
        result.append(text, i, len);
        used += w;
        prev = w;
        i += len;
    }
    return result + (width > 0 ? "…" : "") + color::BASE;
}

void printHeader(std::ostream& out, const std::string& title) {
    const std::string line(std::max<std::size_t>(40, displayWidth(title) + 4), '=');
    out << paint(line, color::CYAN) << '\n'
        << "  " << paint(title, color::BOLD) << '\n'
        << paint(line, color::CYAN) << '\n';
}

std::string renderTable(const std::vector<std::string>& headers,
                        const std::vector<std::vector<std::string>>& rows) {
    std::vector<std::size_t> widths(headers.size(), 0);
    for (std::size_t c = 0; c < headers.size(); ++c) {
        widths[c] = displayWidth(headers[c]);
    }
    for (const auto& row : rows) {
        for (std::size_t c = 0; c < row.size() && c < widths.size(); ++c) {
            widths[c] = std::max(widths[c], displayWidth(row[c]));
        }
    }

    std::string border = "+";
    for (const auto w : widths) {
        border += std::string(w + 2, '-') + "+";
    }
    auto renderRow = [&](const std::vector<std::string>& cells) {
        std::string line = "|";
        for (std::size_t c = 0; c < widths.size(); ++c) {
            const std::string cell = c < cells.size() ? cells[c] : "";
            line += " " + padRight(cell, widths[c]) + " |";
        }
        return line + "\n";
    };

    std::string result = border + "\n" + renderRow(headers) + border + "\n";
    for (const auto& row : rows) {
        result += renderRow(row);
    }
    return result + border + "\n";
}

Block box(const Block& content, std::size_t width, const char* borderColor, const std::string& title) {
    // width 是含框線的總寬，內容區左右各留 1 格空白
    const std::size_t inner = width < 4 ? 0 : width - 4;
    std::string top = "╭";
    if (!title.empty()) {
        const std::string label = " " + title + " ";
        top += "─" + paint(label, color::BOLD) + std::string(borderColor) +
               repeat("─", width - 3 - std::min(width - 3, displayWidth(label)));
    } else {
        top += repeat("─", width - 2);
    }
    top += "╮";

    Block result;
    result.push_back(paint(top, borderColor));
    const auto addRow = [&](const std::string& line) {
        result.push_back(paint("│", borderColor) + " " + padRight(line, inner) + " " + paint("│", borderColor));
    };
    for (const auto& line : content) {
        // 一行裡有換行（例如 renderTable 的整張表）就拆成好幾行，每行都包框；結尾的換行不多畫空行
        std::size_t start = 0;
        for (std::size_t nl = line.find('\n'); nl != std::string::npos; nl = line.find('\n', start)) {
            addRow(line.substr(start, nl - start));
            start = nl + 1;
        }
        if (start == 0 || start < line.size()) {
            addRow(line.substr(start));
        }
    }
    result.push_back(paint("╰" + repeat("─", width - 2) + "╯", borderColor));
    return result;
}

Block beside(const std::vector<Block>& blocks, std::size_t gap) {
    std::size_t height = 0;
    std::vector<std::size_t> widths;
    for (const auto& block : blocks) {
        height = std::max(height, block.size());
        std::size_t w = 0;
        for (const auto& line : block) {
            w = std::max(w, displayWidth(line));
        }
        widths.push_back(w);
    }
    Block result(height);
    for (std::size_t row = 0; row < height; ++row) {
        for (std::size_t b = 0; b < blocks.size(); ++b) {
            const std::string cell = row < blocks[b].size() ? blocks[b][row] : "";
            const bool last = b + 1 == blocks.size();
            result[row] += last ? cell : padRight(cell, widths[b]) + std::string(gap, ' ');
        }
    }
    return result;
}

std::string rule(std::size_t width) { return paint(repeat("─", width), color::GRAY); }

// ── 全螢幕：視窗大小 ──

namespace {

bool fullScreenOn = true;
ScreenSize currentSize = DEFAULT_SCREEN;
// 偵測畫面大小時，使用者在同一行多打的文字（例如輸入重導向的第一行「1」），留給下一次 readLine
std::optional<std::string> pendingInput;

// text[i] 開始是不是一個游標位置回報「ESC [ 數字 ; 數字 R」，或 DECXCPR 的「ESC [ ? 數字 ; 數字 R」
// （後面可能多一個頁碼「; 數字」）；是的話回傳長度和解析出的大小
std::optional<std::pair<std::size_t, ScreenSize>> cursorReportAt(std::string_view text, std::size_t i) {
    if (i + 1 >= text.size() || text[i] != '\x1b' || text[i + 1] != '[') {
        return std::nullopt;
    }
    std::size_t pos = i + 2;
    const bool extended = pos < text.size() && text[pos] == '?';
    if (extended) {
        ++pos;
    }
    // 讀一個 1～4 位數的數字（終端機不會超過 9999 列），也避免數字太大溢位
    const auto readNumber = [&]() -> std::optional<std::size_t> {
        const std::size_t start = pos;
        std::size_t number = 0;
        while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
            number = number * 10 + static_cast<std::size_t>(text[pos] - '0');
            ++pos;
        }
        if (pos == start || pos - start > 4) {
            return std::nullopt;
        }
        return number;
    };
    const auto at = [&](char c) { return pos < text.size() && text[pos] == c; };
    const auto row = readNumber();
    if (!row || *row == 0 || !at(';')) {
        return std::nullopt;
    }
    ++pos;
    const auto col = readNumber();
    if (!col || *col == 0) {
        return std::nullopt;
    }
    if (extended && at(';')) {
        ++pos;
        if (!readNumber()) {
            return std::nullopt;
        }
    }
    if (!at('R')) {
        return std::nullopt;
    }
    ++pos;
    return std::pair{pos - i, ScreenSize{*col, *row}};
}

}  // namespace

void setFullScreenEnabled(bool enabled) { fullScreenOn = enabled; }

bool fullScreenEnabled() { return fullScreenOn; }

ScreenSize screenSize() { return currentSize; }

void setScreenSize(ScreenSize size) { currentSize = size; }

// 全螢幕時比視窗少 1 欄：最後一欄永遠不寫字（只用 \x1b[K 塗白），任何一列都不會剛好寫滿而觸發自動換行
std::size_t screenWidth() { return fullScreenOn ? currentSize.cols - std::min<std::size_t>(currentSize.cols, 1) : LEGACY_WIDTH; }

std::size_t screenHeight() { return fullScreenOn ? currentSize.rows : 0; }

std::optional<ScreenSize> parseCursorReport(std::string_view line) {
    std::optional<ScreenSize> last;
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (const auto report = cursorReportAt(line, i)) {
            last = report->second;
            i += report->first - 1;
        }
    }
    return last;
}

std::string stripCursorReports(std::string_view line) {
    std::string result;
    for (std::size_t i = 0; i < line.size();) {
        if (const auto report = cursorReportAt(line, i)) {
            i += report->first;
        } else {
            result += line[i];
            ++i;
        }
    }
    return result;
}

ScreenSize chooseScreenSize(std::optional<ScreenSize> reported) {
    if (!reported || reported->cols < DEFAULT_SCREEN.cols || reported->rows < DEFAULT_SCREEN.rows) {
        return DEFAULT_SCREEN;
    }
    return {std::min(reported->cols, MAX_SCREEN.cols), std::min(reported->rows, MAX_SCREEN.rows)};
}

namespace {
// 讀一行（不加提示前綴）：去掉游標位置回報；首頁裡輸入「~」就丟出 GoHome
std::optional<std::string> readInput(Io& io, const std::string& prompt) {
    io.out << prompt << std::flush;
    std::optional<std::string> line;
    if (pendingInput) {
        line = std::move(*pendingInput);
        pendingInput.reset();
    } else {
        line = common::readLine(io.in);
        if (line && line->find('\x1b') != std::string::npos) {
            *line = stripCursorReports(*line);
        }
    }
    if (line && homeDepth > 0 && isGoHome(*line)) {
        throw GoHome{};
    }
    return line;
}
}  // namespace

std::optional<std::string> readLine(Io& io, const std::string& prompt) { return readInput(io, withHomeHint(prompt)); }

bool detectScreenSize(Io& io, const std::string& prompt) {
    // ESC 7 記住提示後面的游標位置；游標移到右下角（超出範圍會停在最後一列、最後一欄），要求回報游標位置
    // （就是視窗大小），ESC 8 再回到提示後面：終端機回顯的回報印在這裡，等一下清畫面就清掉
    // 同時送 \x1b[?6n（DECXCPR）：Windows Terminal 在使用者還沒按過任何鍵時（開場那一次），會把 \x1b[6n 的
    // 回報「ESC[列;欄R」當成 Shift+Alt+F3 這類功能鍵吃掉，getline 讀不到；「ESC[?列;欄;1R」不會被誤認，一樣讀得到
    // 提示印完才隱藏文字（SGR 8，再把字色設成跟白底一樣，不支援 SGR 8 的終端機也看不到）：
    // 終端機回顯的回報「^[[?41;156;1R」印出來也看不到；讀完立刻恢復顏色
    io.out << prompt << "\x1b[8;38;5;231m\x1b" "7\x1b[999;999H\x1b[6n\x1b[?6n\x1b" "8" << std::flush;
    const auto line = common::readLine(io.in);
    io.out << color::BASE << std::flush;
    if (!line) {
        return false;
    }
    const std::optional<ScreenSize> reported = parseCursorReport(*line);
    currentSize = chooseScreenSize(reported);
    const std::string rest = stripCursorReports(*line);
    if (rest.find_first_not_of(" \t") != std::string::npos) {
        pendingInput = rest;
    }
    if (reported && (reported->cols < DEFAULT_SCREEN.cols || reported->rows < DEFAULT_SCREEN.rows)) {
        // 視窗太小：版面用 100×40，提示放大後重新偵測（印在左上角，小視窗也看得到）
        clearScreen(io.out);
        io.out << paint(t("視窗太小（偵測到 ", "Window too small (detected ") + std::to_string(reported->cols) + "×" +
                            std::to_string(reported->rows) + t("）", ")"),
                        color::RED)
               << '\n'
               << t("請把視窗放大到至少 100×40，再到首頁選「重新偵測畫面大小」。",
                    "Please enlarge it to at least 100×40, then choose \"Detect screen size\" on the home page.")
               << '\n';
        if (!pendingInput) {
            readLine(io, paint(t("按 Enter 繼續…", "Press Enter to continue..."), color::GRAY));
        }
    }
    clearScreen(io.out);
    return true;
}

std::optional<int> readInt(Io& io, const std::string& prompt, int minimum, int maximum) {
    while (true) {
        const auto line = readLine(io, prompt);
        if (!line) {
            return std::nullopt;
        }
        const auto value = common::parseInt(*line);
        if (value && *value >= minimum && *value <= maximum) {
            return value;
        }
        io.out << t("請輸入 ", "Enter a number from ") << minimum << t(" 到 ", " to ") << maximum << t("。", ".")
               << '\n';
    }
}

void waitEnter(Io& io) {
    readLine(io, paint(t("按 Enter 繼續…", "Press Enter to continue..."), color::GRAY));
}

std::string Hotkeys::add(Action action) {
    actions_.push_back(std::move(action));
    const int number = static_cast<int>(actions_.size());
    // 兩種顏色都只是包住同樣的數字，顏色碼不佔寬度，所以按下時排版不會位移
    return paint(std::to_string(number), isPressed(number) ? color::KEY_PRESSED : color::KEY);
}

std::string pressedStyle(const std::string& text) {
    const std::string base = color::BASE;
    std::string result = color::PRESSED_BASE;
    std::size_t start = 0;
    for (auto pos = text.find(base); pos != std::string::npos; pos = text.find(base, start)) {
        result.append(text, start, pos - start);
        result += color::PRESSED_BASE;
        start = pos + base.size();
    }
    result.append(text, start, std::string::npos);
    return result + color::BASE;
}

Block card(Hotkeys& keys, Action action, const Block& content, std::size_t width, const char* borderColor,
           const std::string& title) {
    // 先看下一個號碼是不是被按下的那個，再登記
    const bool pressed = keys.isPressed(keys.nextNumber());
    const std::string number = keys.add(std::move(action)) + " ";
    Block lines = content;
    std::string label = title;
    if (!title.empty()) {
        label = number + title;
    } else {
        const auto first = std::find_if(lines.begin(), lines.end(), [](const std::string& s) { return !s.empty(); });
        if (first != lines.end()) {
            *first = number + *first;
        } else {
            lines.insert(lines.begin(), number);
        }
    }
    Block result = box(lines, width, pressed ? color::KEY : borderColor, label);
    if (pressed) {
        for (auto& line : result) {
            line = pressedStyle(line);
        }
    }
    return result;
}

bool Hotkeys::press(Io& io, int number) const {
    if (number < 1 || number > static_cast<int>(actions_.size())) {
        return false;
    }
    actions_[static_cast<std::size_t>(number - 1)](io);
    return true;
}

namespace {

std::chrono::milliseconds currentPressDelay{150};
bool animationsOn = true;
Sleeper sleeper;  // 空的表示用 std::this_thread::sleep_for

// 頁面轉場：每行間隔約 8 毫秒，整頁最多 200 毫秒
constexpr std::chrono::milliseconds TRANSITION_LINE_DELAY{8};
constexpr std::chrono::milliseconds TRANSITION_MAX{200};

// 底部說明列：0 返回、~ 回首頁、Enter 重新整理、L 切換語言、最後更新時間；
// 「橘色數字就是按鈕」放得下才顯示，整列不超過畫面寬度
std::string helpLine(const std::string& updated) {
    const std::string gap = "   ";
    std::string line = paint("0", color::KEY) + ' ' + t("返回／離開", "Back / Exit");
    if (homeDepth > 0 && !drawingHome) {
        line += gap + paint("~", color::KEY) + ' ' + t("回首頁", "Home");
    }
    line += gap + paint("Enter", color::KEY) + ' ' + t("重新整理", "Refresh");
    line += gap + paint("L", color::KEY) + ' ' + t("English", "中文");
    const std::string time = updated.empty() ? "" : gap + paint(updated, color::GRAY);
    const std::string hint = gap + paint(t("橘色數字就是按鈕", "Orange numbers are buttons"), color::GRAY);
    if (displayWidth(line + hint + time) < screenWidth()) {
        line += hint;
    }
    return line + time;
}

// 清畫面後印出整個畫面和底部說明列；transition 為 true 時一行一行輸出（輸出的位元組完全一樣，只差停頓）
void drawScreen(Io& io, const Block& screen, const std::string& updated, bool transition = false) {
    Block lines;
    for (const auto& line : screen) {
        lines.push_back(line + "\x1b[K");  // \x1b[K：把這行剩下的部分也塗成白底
    }
    lines.push_back("");
    lines.push_back(helpLine(updated));

    // 用微秒算：行數很多時，毫秒整數除法會變成 0、整頁沒有轉場
    const std::chrono::microseconds lineDelay =
        std::min<std::chrono::microseconds>(TRANSITION_LINE_DELAY, std::chrono::microseconds{TRANSITION_MAX} /
                                                                       static_cast<long long>(lines.size()));
    clearScreen(io.out);
    for (const auto& line : lines) {
        io.out << line << '\n';
        if (transition) {
            io.out << std::flush;
            sleepFor(lineDelay);
        }
    }
}

// 每一列剛好 screenWidth() 格：太長截斷加「…」，太短補白底空白
void fillRows(Block& rows) {
    const std::size_t width = screenWidth();
    for (auto& row : rows) {
        row = fitColored(row, width);
        // 補到 screenWidth() 格，\x1b[K 把視窗最後一欄也塗成白底（不寫字，不會自動換行）
        row = color::BASE + row + color::BASE + std::string(width - std::min(width, displayWidth(row)), ' ') + "\x1b[K";
    }
}

// 全螢幕的一頁：剛好 screenHeight() 列。最上面是導覽列（bar），接著是這一頁的內容，不夠就補空行；
// 倒數第 3 列是訊息列（分頁資訊、錯誤訊息），倒數第 2 列是說明列，最後一列是輸入提示。
// 內容超過一頁時，在 keys 最後加「上一頁」「下一頁」兩個號碼（pageIndex 超過最後一頁時拉回來）
Block fullScreenRows(Hotkeys& keys, const Block& bar, const Block& content, std::size_t& pageIndex,
                     const std::string& error, const std::string& prompt, const std::string& updated) {
    const std::size_t height = screenHeight();
    const std::size_t perPage = std::max<std::size_t>(1, height - std::min(height, bar.size() + 3));
    const std::size_t pages = std::max<std::size_t>(1, (content.size() + perPage - 1) / perPage);
    pageIndex = std::min(pageIndex, pages - 1);

    std::string message;
    if (pages > 1) {
        message = t("第 ", "Page ") + std::to_string(pageIndex + 1) + t("／", "/") + std::to_string(pages) +
                  t(" 頁", "") + "   ";
        message += keys.add([&pageIndex](Io&) { pageIndex -= pageIndex > 0 ? 1 : 0; }) + t(" 上一頁", " Prev") + "   ";
        message += keys.add([&pageIndex](Io&) { ++pageIndex; }) + t(" 下一頁", " Next");
    }
    if (!error.empty()) {
        message += (message.empty() ? "" : "   ") + paint(error, color::RED);
    }

    Block rows = bar;
    const auto first = content.begin() + static_cast<std::ptrdiff_t>(pageIndex * perPage);
    const std::size_t shown = std::min(perPage, content.size() - pageIndex * perPage);
    rows.insert(rows.end(), first, first + static_cast<std::ptrdiff_t>(shown));
    rows.resize(std::max(rows.size(), height - std::min(height, std::size_t{3})), "");
    rows.push_back(message);
    rows.push_back(helpLine(updated));
    rows.push_back(prompt);
    fillRows(rows);
    return rows;
}

// 全螢幕畫面：每一列用游標定位印在固定的列，最後游標停在最後一列的 promptWidth 格之後，等使用者輸入
void drawFullScreen(Io& io, const Block& rows, std::size_t promptWidth, bool transition) {
    const std::chrono::microseconds lineDelay = std::min<std::chrono::microseconds>(
        TRANSITION_LINE_DELAY,
        std::chrono::microseconds{TRANSITION_MAX} / static_cast<long long>(std::max<std::size_t>(1, rows.size())));
    clearScreen(io.out);
    for (std::size_t r = 0; r < rows.size(); ++r) {
        io.out << "\x1b[" << r + 1 << ";1H" << rows[r];
        if (transition) {
            io.out << std::flush;
            sleepFor(lineDelay);
        }
    }
    // 提示列補滿了空白，游標移回提示文字後面
    io.out << "\x1b[" << rows.size() << ';' << std::min(promptWidth, screenWidth() - 1) + 1 << 'H';
}

}  // namespace

void setPressDelay(std::chrono::milliseconds delay) { currentPressDelay = delay; }

std::optional<std::string> showPage(Io& io, const Block& content, const std::string& prompt) {
    if (!fullScreenOn) {
        clearScreen(io.out);
        for (const auto& line : content) {
            io.out << line << '\n';
        }
        return readLine(io, prompt);
    }
    // 內容太多時只顯示放得下的部分（這種頁面只有幾行），提示固定在最後一列
    Block rows(content.begin(), content.begin() + static_cast<std::ptrdiff_t>(
                                                      std::min(content.size(), screenHeight() - std::min<std::size_t>(screenHeight(), 1))));
    rows.resize(screenHeight() - std::min<std::size_t>(screenHeight(), 1), "");
    const std::string shownPrompt = withHomeHint(prompt);
    rows.push_back(shownPrompt);
    fillRows(rows);
    drawFullScreen(io, rows, displayWidth(shownPrompt), false);
    return readInput(io, "");
}

std::chrono::milliseconds pressDelay() { return currentPressDelay; }

void setAnimationsEnabled(bool enabled) { animationsOn = enabled; }

bool animationsEnabled() { return animationsOn; }

void setSleeper(Sleeper newSleeper) { sleeper = std::move(newSleeper); }

void sleepFor(std::chrono::microseconds duration) {
    if (sleeper) {
        sleeper(duration);
    } else {
        std::this_thread::sleep_for(duration);
    }
}

namespace {

constexpr std::size_t COUNTDOWN_GAP = 2;      // 路徑和外送倒數之間至少空幾格

std::vector<PageTitle> pathStack;
// 路徑裡前幾層已經有畫面顯示過導覽列；比它多出來的是 openFeature 剛加進來、還沒顯示的標題
std::size_t shownDepth = 0;

// 一個 runScreen 在路徑上的範圍：進來時加標題、決定要不要顯示導覽列，離開時（任何 return）還原
class PageScope {
public:
    // 標題跟路徑最後一層一樣（例如功能名稱「美食轉盤」裡第一頁也叫「美食轉盤」）時不重複加
    explicit PageScope(const PageTitle& title)
        : ownsTitle_(!title.zh.empty() && (pathStack.empty() || pathStack.back().zh != title.zh)),
          outerShownDepth_(shownDepth) {
        if (ownsTitle_) {
            pathStack.push_back(title);
        }
        showsBar_ = pathStack.size() > shownDepth;
        if (showsBar_) {
            shownDepth = pathStack.size();
        }
    }
    ~PageScope() {
        if (ownsTitle_ && !pathStack.empty()) {
            pathStack.pop_back();
        }
        shownDepth = outerShownDepth_;
    }
    PageScope(const PageScope&) = delete;
    PageScope& operator=(const PageScope&) = delete;

    // 有導覽列時在畫面最上面加一個空行和灰色導覽列（空行讓每一頁的開頭跟上一頁分開）；沒有時原樣回傳。
    // countdown（外送倒數）不是空的時放在那一行最右邊，路徑寬度不夠就先截斷路徑，倒數一定完整；
    // 沒有導覽列的畫面也加一個空行和只有倒數的一行，前台每一頁都看得到
    Block withBar(Block screen, const std::string& countdown) const {
        if (!showsBar_ && countdown.empty()) {
            return screen;
        }
        std::string line;
        if (countdown.empty()) {
            line = paint(breadcrumbText(pathStack, screenWidth()), color::GRAY);
        } else {
            // 跟畫面同寬：倒數貼齊右邊界
            const std::size_t width = screenWidth();
            const std::size_t right = displayWidth(countdown);
            const std::string path =
                showsBar_ ? paint(breadcrumbText(pathStack, width - right - COUNTDOWN_GAP), color::GRAY) : "";
            line = padRight(path, width - right) + countdown;
        }
        screen.insert(screen.begin(), {"", line});
        return screen;
    }

private:
    bool ownsTitle_;
    std::size_t outerShownDepth_;
    bool showsBar_ = false;
};

}  // namespace

void pushPageTitle(const PageTitle& title) { pathStack.push_back(title); }

void popPageTitle() {
    if (!pathStack.empty()) {
        pathStack.pop_back();
    }
}

const std::vector<PageTitle>& pagePath() { return pathStack; }

std::string breadcrumbText(const std::vector<PageTitle>& path, std::size_t width) {
    std::string text;
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (i > 0) {
            text += " › ";
        }
        text += t(path[i].zh, path[i].en.empty() ? path[i].zh : path[i].en);
    }
    if (displayWidth(text) <= width) {
        return text;
    }
    // 太長：從左邊一個字一個字丟掉（跳過 UTF-8 的後續位元組），直到「…」加剩下的放得下，最內層的頁面一定看得到
    const std::string ellipsis = "…";
    std::size_t start = 0;
    while (start < text.size() && displayWidth(ellipsis) + displayWidth(std::string_view(text).substr(start)) > width) {
        ++start;
        while (start < text.size() && (static_cast<unsigned char>(text[start]) & 0xC0) == 0x80) {
            ++start;
        }
    }
    return ellipsis + text.substr(start);
}

namespace {

DeliveryProvider deliveryProvider;
Clock clockNow;
bool countdownVisible = false;
std::optional<int> deliveredShownId;  // 已經顯示過「已送達」的訂單，不再顯示
DeliveryView lastDelivery;

// 問 provider、用現在時間算出這次重畫的外送狀態；送達的訂單只有第一次會得到 Delivered
DeliveryView refreshDelivery() {
    lastDelivery = {};
    if (!countdownVisible || !deliveryProvider) {
        return lastDelivery;
    }
    const std::optional<DeliveryStatus> status = deliveryProvider();
    if (!status) {
        return lastDelivery;
    }
    const auto now = clockNow ? clockNow() : std::chrono::system_clock::now();
    if (now < status->arrival) {
        // 剩 12 分 30 秒顯示「約 13 分鐘」，剩不到 1 分鐘也顯示 1 分鐘
        lastDelivery = {DeliveryPhase::OnTheWay,
                        static_cast<int>(std::chrono::ceil<std::chrono::minutes>(status->arrival - now).count())};
    } else if (deliveredShownId != status->orderId) {
        deliveredShownId = status->orderId;
        lastDelivery = {DeliveryPhase::Delivered, 0};
    }
    return lastDelivery;
}

std::string countdownText(const DeliveryView& view) {
    switch (view.phase) {
        case DeliveryPhase::OnTheWay:
            return paint(t("🛵 外送中・約 ", "🛵 On the way · ~") + std::to_string(view.minutes) +
                             t(" 分鐘送達", " min"),
                         color::GREEN);
        case DeliveryPhase::Delivered:
            return paint(t("🛵 已送達", "🛵 Delivered"), color::GREEN);
        case DeliveryPhase::None:
            break;
    }
    return "";
}

}  // namespace

void setDeliveryProvider(DeliveryProvider provider) {
    deliveryProvider = std::move(provider);
    deliveredShownId.reset();
    lastDelivery = {};
}

bool hasDeliveryProvider() { return static_cast<bool>(deliveryProvider); }

void setClock(Clock clock) { clockNow = std::move(clock); }

std::string lastUpdatedText() {
    // 台灣時間：跟 schedule::nowTaipei() 同一個規則（UTC＋8 小時，不看電腦設定的時區），但保留秒數；
    // 測試用 setClock 換成假的時間
    const auto now = std::chrono::floor<std::chrono::seconds>(clockNow ? clockNow() : std::chrono::system_clock::now());
    const auto taipei = now + std::chrono::hours{TAIPEI_UTC_OFFSET_HOURS};
    const std::chrono::hh_mm_ss<std::chrono::seconds> time{taipei - std::chrono::floor<std::chrono::days>(taipei)};
    char text[9];
    std::snprintf(text, sizeof text, "%02d:%02d:%02d", static_cast<int>(time.hours().count()),
                  static_cast<int>(time.minutes().count()), static_cast<int>(time.seconds().count()));
    return t("最後更新 ", "Updated ") + text;
}

namespace {

// 切換語言後重畫：保留原本的時間，只把前面的字換成目前的語言
std::string relabelUpdated(const std::string& updated) {
    const std::size_t space = updated.rfind(' ');
    return space == std::string::npos ? updated : t("最後更新 ", "Updated ") + updated.substr(space + 1);
}

}  // namespace

void setDeliveryCountdownVisible(bool visible) {
    countdownVisible = visible;
    lastDelivery = {};
}

DeliveryView currentDelivery() { return lastDelivery; }

namespace {
void runScreenLoop(Io& io, const std::function<Block(Hotkeys&)>& render, const PageTitle& title,
                   const TextHandler& onText, bool home) {
    // 這一層畫面是不是首頁；離開（包含 GoHome 丟出去）時還原外層的值
    struct HomeFlag {
        bool outer;
        explicit HomeFlag(bool home) : outer(drawingHome) { drawingHome = home; }
        ~HomeFlag() { drawingHome = outer; }
        HomeFlag(const HomeFlag&) = delete;
        HomeFlag& operator=(const HomeFlag&) = delete;
    } homeFlag(home);
    std::string updated = lastUpdatedText();  // 上次讀資料的時間：進來時各模組已經讀過
    const PageScope page(title);
    std::string error;
    bool newScreen = true;  // 剛進來算換到新畫面；之後只有動作換過畫面（清過畫面）才算
    std::size_t pageIndex = 0;  // 全螢幕時內容超過一頁，目前在第幾頁（從 0 開始）
    while (true) {
        if (home) {
            // 回到首頁時沒有畫面拿著舊資料的指標：放掉重新讀檔時留著的舊資料，再讀最新的。
            // 要在算外送倒數之前讀，倒數和底列的外送狀態才會跟 🔔 一樣是最新的
            common::releaseRetired();
            refreshData();
        }
        Hotkeys keys;
        // 每次重畫算一次外送倒數；同一次的按下回饋重畫沿用同一個結果，「已送達」不會閃掉
        const std::string countdown = countdownText(refreshDelivery());
        const std::string prompt = onText ? t("輸入關鍵字或號碼後按 Enter > ", "Enter a keyword or number > ")
                                          : t("輸入號碼後按 Enter > ", "Enter a number > ");
        // 全螢幕：導覽列、內容、訊息、說明、提示排成剛好一整個視窗；關閉時照舊（輸出跟以前逐位元組相同）
        const auto draw = [&](Hotkeys& drawKeys, bool transition) {
            if (fullScreenOn) {
                // render 先登記畫面上的號碼，fullScreenRows 再把分頁號碼接在後面
                const Block content = render(drawKeys);
                drawFullScreen(io,
                               fullScreenRows(drawKeys, page.withBar({}, countdown), content, pageIndex, error, prompt,
                                              updated),
                               displayWidth(prompt), transition);
            } else {
                drawScreen(io, page.withBar(render(drawKeys), countdown), updated, transition);
            }
        };
        draw(keys, newScreen && animationsOn);
        newScreen = false;
        if (!error.empty() && !fullScreenOn) {
            io.out << paint(error, color::RED) << '\n';
        }
        const std::string shownError = error;
        error.clear();

        // 首頁本身輸入「~」：readInput 丟出 GoHome，runHome 接住後重畫首頁
        const auto line = readInput(io, fullScreenOn ? "" : prompt);
        if (!line) {
            return;
        }
        if (line->find_first_not_of(" \t") == std::string::npos) {
            // 直接按 Enter：重新讀資料、重畫同一頁（pageIndex 不變）
            refreshData();
            updated = lastUpdatedText();
            if (!onText) {
                continue;
            }
        }
        const auto choice = common::parseInt(*line);
        if (onText) {
            // 可以輸入文字的畫面：只有剛好一個 L 才切換語言，「Lemon」這種要交給 onText
            const auto first = line->find_first_not_of(" \t");
            const std::string text = first == std::string::npos
                                         ? ""
                                         : line->substr(first, line->find_last_not_of(" \t") - first + 1);
            if (text == "L" || text == "l") {
                setLang(lang() == Lang::Zh ? Lang::En : Lang::Zh);
                updated = relabelUpdated(updated);  // 時間不變，只換「最後更新／Updated」的語言
                continue;
            }
            // 不是畫面上的號碼（例如搜尋「85」找 85度C）也當文字；0 仍是返回
            if (!choice || *choice < 0 || *choice > static_cast<int>(keys.size())) {
                onText(io, text);
                continue;
            }
        } else {
            const auto letter = line->find_first_not_of(" \t");
            if (letter != std::string::npos && (line->at(letter) == 'L' || line->at(letter) == 'l')) {
                setLang(lang() == Lang::Zh ? Lang::En : Lang::Zh);
                updated = relabelUpdated(updated);  // 時間不變，只換「最後更新／Updated」的語言
                continue;
            }
        }
        if (choice && *choice == 0) {
            return;
        }
        if (!choice || *choice < 1 || *choice > static_cast<int>(keys.size())) {
            error = t("畫面上沒有這個號碼，請再試一次。", "That number isn't on screen, please try again.");
            continue;
        }
        // 按下回饋：用新的 Hotkeys 重畫一次，被按的號碼／卡片會呈現按下的樣子，停一下再執行。
        // 動作一律從第一次畫的 keys 執行，第二次畫只是給人看的
        if (animationsOn) {
            Hotkeys pressedKeys;
            pressedKeys.setPressed(*choice);
            error = shownError;  // 按下回饋重畫時畫面要跟剛才一樣
            draw(pressedKeys, false);
            error.clear();
            io.out << std::flush;
            if (currentPressDelay.count() > 0) {
                sleepFor(currentPressDelay);
            }
        }
        const auto clearsBefore = clearCount;
        keys.press(io, *choice);
        newScreen = clearCount != clearsBefore;
        if (newScreen) {
            updated = lastUpdatedText();  // 從別的畫面回來：那些畫面可能重新讀過資料
        }
    }
}
}  // namespace

void runScreen(Io& io, const std::function<Block(Hotkeys&)>& render, const PageTitle& title,
               const TextHandler& onText) {
    runScreenLoop(io, render, title, onText, false);
}

void runHome(Io& io, const std::function<Block(Hotkeys&)>& render, const PageTitle& title) {
    struct HomeDepth {
        HomeDepth() { ++homeDepth; }
        ~HomeDepth() { --homeDepth; }
        HomeDepth(const HomeDepth&) = delete;
        HomeDepth& operator=(const HomeDepth&) = delete;
    } depth;
    while (true) {
        try {
            runScreenLoop(io, render, title, {}, true);
            return;
        } catch (const GoHome&) {
            // 任何畫面輸入「~」：中間的畫面都已經離開（沒存的資料不存），重新進入首頁
        }
    }
}

}  // namespace ui
