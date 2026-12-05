#include "ui/widgets.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <istream>
#include <ostream>
#include <utility>

#include "common/input.h"

namespace ui {

namespace {

Lang currentLang = Lang::Zh;

// 判斷 Unicode 碼位是不是全形（佔兩格）
bool isWide(std::uint32_t cp) {
    return (cp >= 0x1100 && cp <= 0x115F) || cp == 0x23F0 || cp == 0x2615 || cp == 0x26A1 ||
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
// 清畫面照 AGENTS.md 規定只用 \x1b[2J\x1b[H（清除畫面、游標移到左上角）
void clearScreen(std::ostream& out) { out << color::BASE << "\x1b[2J\x1b[H"; }

void restoreTerminal(std::ostream& out) { out << "\x1b[0m\x1b[2J\x1b[H"; }

std::size_t displayWidth(std::string_view text) {
    std::size_t width = 0;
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
        width += charWidth(decode(text, i, len));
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
    while (i < text.size()) {
        std::size_t len = 1;
        const std::size_t w = charWidth(decode(text, i, len));
        if (used + w + 1 > width) {  // 留 1 格給「…」
            break;
        }
        result.append(text, i, len);
        used += w;
        i += len;
    }
    return result + "…";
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
    for (const auto& line : content) {
        result.push_back(paint("│", borderColor) + " " + padRight(line, inner) + " " + paint("│", borderColor));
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

std::optional<std::string> readLine(Io& io, const std::string& prompt) {
    io.out << prompt << std::flush;
    return common::readLine(io.in);
}

void waitEnter(Io& io) {
    readLine(io, paint(t("按 Enter 繼續…", "Press Enter to continue..."), color::GRAY));
}

std::string Hotkeys::add(Action action) {
    actions_.push_back(std::move(action));
    return paint(std::to_string(actions_.size()), color::KEY);
}

bool Hotkeys::press(Io& io, int number) const {
    if (number < 1 || number > static_cast<int>(actions_.size())) {
        return false;
    }
    actions_[static_cast<std::size_t>(number - 1)](io);
    return true;
}

void runScreen(Io& io, const std::function<Block(Hotkeys&)>& render) {
    std::string error;
    while (true) {
        Hotkeys keys;
        const Block screen = render(keys);
        clearScreen(io.out);
        for (const auto& line : screen) {
            io.out << line << "\x1b[K\n";  // \x1b[K：把這行剩下的部分也塗成白底
        }
        io.out << '\n'
               << paint("0", color::KEY) << ' ' << t("返回／離開", "Back / Exit") << "   "
               << paint("L", color::KEY) << ' ' << t("English", "中文") << "   "
               << paint(t("橘色數字就是按鈕", "Orange numbers are buttons"), color::GRAY) << '\n';
        if (!error.empty()) {
            io.out << paint(error, color::RED) << '\n';
            error.clear();
        }

        const auto line = readLine(io, t("輸入號碼後按 Enter > ", "Enter a number > "));
        if (!line) {
            return;
        }
        const auto letter = line->find_first_not_of(" \t");
        if (letter != std::string::npos && (line->at(letter) == 'L' || line->at(letter) == 'l')) {
            setLang(lang() == Lang::Zh ? Lang::En : Lang::Zh);
            continue;
        }
        const auto choice = common::parseInt(*line);
        if (choice && *choice == 0) {
            return;
        }
        if (!choice || !keys.press(io, *choice)) {
            error = t("畫面上沒有這個號碼，請再試一次。", "That number isn't on screen, please try again.");
        }
    }
}

}  // namespace ui
