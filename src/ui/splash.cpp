#include <array>
#include <chrono>
#include <cstddef>
#include <ostream>
#include <string>
#include <string_view>

#include "ui/app.h"
#include "ui/widgets.h"

namespace ui {

namespace {

constexpr std::size_t GLYPH_WIDTH = 14;
constexpr std::size_t GLYPH_HEIGHT = 18;

// 「台大訂餐系統」的點陣：每字 14 點寬、18 點高，# 是筆畫，自己畫的（沒有用字型檔）。
// 畫的時候上下兩點合成一格（▀ ▄ █），一格大約是 1:2 的長方形，所以一點接近正方形；
// 斜筆畫每往下一點只移一格、且上下兩點左右重疊，畫出來才會連成一條線
constexpr std::array<std::array<std::string_view, GLYPH_HEIGHT>, 6> GLYPHS = {{
    {"......##......",  // 台
     ".....##.......",
     "....##........",
     "...##.....##..",
     "..##.......##.",
     ".############.",
     "..............",
     "..............",
     "..##########..",
     "..#........#..",
     "..#........#..",
     "..#........#..",
     "..#........#..",
     "..#........#..",
     "..#........#..",
     "..#........#..",
     "..#........#..",
     "..##########.."},
    {"......##......",  // 大
     "......##......",
     "......##......",
     "......##......",
     "##############",
     "......##......",
     "......##......",
     ".....####.....",
     ".....####.....",
     "....##..##....",
     "....##..##....",
     "...##....##...",
     "...##....##...",
     "..##......##..",
     "..##......##..",
     ".##........##.",
     "##..........##",
     "#............#"},
    {"..##..........",  // 訂
     "...##.........",
     "..............",
     "######.#######",
     "..........##..",
     ".####.....##..",
     "..........##..",
     ".####.....##..",
     "..........##..",
     ".####.....##..",
     "..........##..",
     ".#####....##..",
     ".#...#....##..",
     ".#...#....##..",
     ".#...#....##..",
     ".#####....##..",
     ".........###..",
     "........###..."},
    {"######..######",  // 餐
     "..#......##.##",
     "..####....###.",
     ".##..#....###.",
     "##.##....##.##",
     "..##....##...#",
     "......##......",
     "....##..##....",
     "..##..##..##..",
     "##..........##",
     "...########...",
     "...#......#...",
     "...########...",
     "...#......#...",
     "...########...",
     "...#..##......",
     "...#....##....",
     "...####...###."},
    {"...........##.",  // 系
     "...#########..",
     "......##......",
     ".....##.......",
     "....##...##...",
     "...##...##....",
     "..#########...",
     ".......##.....",
     ".....##....##.",
     ".############.",
     "......##......",
     "......##......",
     "..#...##...#..",
     ".##...##...##.",
     "##....##....##",
     "......##......",
     "......##......",
     "....####......"},
    {"..##......#...",  // 統
     ".##....#######",
     "##..#....##...",
     ".####...##..#.",
     "..##...#######",
     ".##..#........",
     "######...#.#..",
     "..##.....#.#..",
     "..##.....#.#..",
     "#.##.#...#.#..",
     "#.##.#...#.#..",
     "..##.....#.#..",
     "..##.....#.#..",
     "..##.....#.#..",
     "..##....##.#..",
     "..##....#..#.#",
     "..##...##..#.#",
     "..##...#...###"},
}};

// 漸層：256 色的灰階 254（淡灰）每格深 1 階到 235（跟一般文字同色），共 20 格，每格 150 毫秒，總長 3 秒。
// 254～235 剛好 20 階，每格都換一個顏色（相鄰不重複），一次只深一階看起來最平順
constexpr int FIRST_GRAY = 254;
constexpr int LAST_GRAY = 235;
constexpr int GRAY_STEP = 1;
constexpr std::chrono::milliseconds FRAME_DELAY{150};
// 整個開場畫面最多 16 行：超過終端機高度會捲動，\x1b[H 回左上角就蓋不到原本那格
constexpr std::size_t TOP_PADDING = 3;
constexpr std::size_t BOTTOM_PADDING = 2;

// 六個字排成一行：9 行高、14×6 + 5 = 89 格寬
Block logo() {
    Block lines;
    for (std::size_t row = 0; row < GLYPH_HEIGHT; row += 2) {
        std::string line;
        for (std::size_t g = 0; g < GLYPHS.size(); ++g) {
            if (g > 0) {
                line += ' ';
            }
            for (std::size_t col = 0; col < GLYPH_WIDTH; ++col) {
                const bool top = GLYPHS[g][row][col] == '#';
                const bool bottom = GLYPHS[g][row + 1][col] == '#';
                line += top && bottom ? "█" : top ? "▀" : bottom ? "▄" : " ";
            }
        }
        lines.push_back(line);
    }
    return lines;
}

}  // namespace

void playSplash(std::ostream& out) {
    if (!animationsEnabled()) {
        return;
    }
    Block screen;
    for (const auto& line : logo()) {
        screen.push_back(line);
    }
    screen.push_back("");
    screen.push_back("NTU Food Order");
    // 全螢幕：上下補空行到剛好一個畫面高，Logo 在視窗正中間；關閉全螢幕時維持原本的上下留白
    const std::size_t height = screenHeight();
    const std::size_t top = height >= screen.size() ? (height - screen.size()) / 2 : TOP_PADDING;
    const std::size_t bottom = height >= screen.size() ? height - screen.size() - top : BOTTOM_PADDING;
    screen.insert(screen.begin(), top, "");
    screen.insert(screen.end(), bottom, "");

    for (int gray = FIRST_GRAY; gray >= LAST_GRAY; gray -= GRAY_STEP) {
        const std::string fg = "\x1b[38;5;" + std::to_string(gray) + "m";
        if (gray == FIRST_GRAY) {
            clearScreen(out);
        } else {
            out << "\x1b[H";  // 回左上角原地覆蓋，不清畫面、不捲動
        }
        for (std::size_t i = 0; i < screen.size(); ++i) {
            // 跟其他畫面一樣：行首先設白底，行尾 \x1b[K 把終端機超過畫面寬度的部分也塗白
            out << color::BASE << paint(center(screen[i], screenWidth()), fg.c_str()) << "\x1b[K";
            if (i + 1 < screen.size()) {
                out << '\n';  // 最後一行不換行，游標停在畫面內，不會捲動
            }
        }
        out << std::flush;
        sleepFor(FRAME_DELAY);
    }
    // 開場結束：先回左上角用 \x1b[J 把 Logo 原地擦成白底，再照規定清畫面（含捲動紀錄）。
    // 有些終端機（例如 Windows 的 VS Code 終端機）收到 \x1b[2J 時是把用過的行捲進捲動紀錄，
    // 不是擦掉，Logo 會留在入口畫面正上方；先原地擦掉，捲上去的就只是空白
    out << color::BASE << "\x1b[H\x1b[J";
    clearScreen(out);
}

}  // namespace ui
