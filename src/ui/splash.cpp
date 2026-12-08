#include <array>
#include <chrono>
#include <ostream>
#include <string>
#include <string_view>

#include "ui/app.h"
#include "ui/widgets.h"

namespace ui {

namespace {

constexpr std::size_t GLYPH_ROWS = 16;
constexpr std::size_t SCREEN_WIDTH = 92;

// 「臺」「大」的點陣：每字 13 點寬、16 點高，# 是筆畫。畫的時候一個點用兩格「██」，
// 字才不會又窄又高（終端機一格大約是 1:2 的長方形）
constexpr std::array<std::array<std::string_view, GLYPH_ROWS>, 2> GLYPHS = {{
    {"......#......",  // 臺
     ".###########.",
     "......#......",
     "...#######...",
     ".............",
     "...#######...",
     "...#.....#...",
     "...#######...",
     "#############",
     "#...........#",
     ".###########.",
     "....#...#....",
     "..#########..",
     "......#......",
     "...#######...",
     "#############"},
    {"......#......",  // 大
     "......#......",
     "......#......",
     "......#......",
     "#############",
     "......#......",
     "......#......",
     ".....#.#.....",
     ".....#.#.....",
     "....#...#....",
     "....#...#....",
     "...#.....#...",
     "..#.......#..",
     ".#.........#.",
     "#...........#",
     "............."},
}};

// 漸層：256 色的灰階 253（淡灰）每格深 2 階到 235（跟一般文字同色），共 10 格，每格 100 毫秒
constexpr int FIRST_GRAY = 253;
constexpr int LAST_GRAY = 235;
constexpr int GRAY_STEP = 2;
constexpr std::chrono::milliseconds FRAME_DELAY{100};
constexpr int TOP_PADDING = 6;  // 上方空行，讓 Logo 落在畫面中間附近

Block logo() {
    Block lines;
    for (std::size_t row = 0; row < GLYPH_ROWS; ++row) {
        std::string line;
        for (std::size_t g = 0; g < GLYPHS.size(); ++g) {
            if (g > 0) {
                line += "    ";
            }
            for (const char dot : GLYPHS[g][row]) {
                line += dot == '#' ? "██" : "  ";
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
    const Block big = logo();
    for (int gray = FIRST_GRAY; gray >= LAST_GRAY; gray -= GRAY_STEP) {
        const std::string fg = "\x1b[38;5;" + std::to_string(gray) + "m";
        const std::string boldFg = "\x1b[1;38;5;" + std::to_string(gray) + "m";
        clearScreen(out);
        out << std::string(TOP_PADDING, '\n');
        for (const auto& line : big) {
            out << paint(center(line, SCREEN_WIDTH), fg.c_str()) << '\n';
        }
        out << '\n'
            << paint(center("訂　　餐　　系　　統", SCREEN_WIDTH), boldFg.c_str()) << "\n\n"
            << paint(center("NTU Food Order", SCREEN_WIDTH), fg.c_str()) << '\n'
            << std::flush;
        sleepFor(FRAME_DELAY);
    }
}

}  // namespace ui
