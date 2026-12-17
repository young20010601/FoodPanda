#include "roulette/screen.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "filter/filter.h"
#include "menu/screen.h"
#include "roulette/roulette.h"
#include "ui/features.h"

namespace roulette {

namespace {

constexpr std::array<const char*, 7> LEGEND_COLORS = {
    ui::color::BLUE, ui::color::GREEN, ui::color::MAGENTA, ui::color::CYAN,
    ui::color::RED,  ui::color::GRAY,  ui::color::LINE,
};
constexpr std::array<int, 7> SECTOR_BACKGROUNDS = {217, 157, 223, 183, 153, 210, 229};
constexpr std::size_t WHEEL_WIDTH = 40;
constexpr std::size_t WHEEL_HEIGHT = 20;
constexpr std::size_t CENTER_LABEL_WIDTH = 24;
constexpr std::size_t ANIMATION_FRAMES = 48;
constexpr int FRAME_DELAY_START_MS = 30;
constexpr int FRAME_DELAY_STEP_MS = 5;
constexpr double TWO_PI = 6.28318530717958647692;
constexpr int WINNER_BACKGROUND = 220;
constexpr int CENTER_BACKGROUND = 238;

struct ViewState {
    std::string category;
    std::vector<const common::Store*> stores;
    std::optional<std::size_t> winner;
    int winnerId = 0;  // 抽中的店家編號：重新讀菜單後用它找回同一家店
    bool choosingAfterDecline = false;
    std::string notice;
};

const char* sectorColor(std::size_t index) {
    return LEGEND_COLORS[index % LEGEND_COLORS.size()];
}

std::string categoryLabel(const std::string& category) {
    return ui::t(category, filter::categoryEnglish(category));
}

int sectorBackground(std::size_t index, const std::optional<std::size_t>& winner) {
    return winner && *winner == index ? WINNER_BACKGROUND
                                      : SECTOR_BACKGROUNDS[index % SECTOR_BACKGROUNDS.size()];
}

struct WheelLabel {
    std::size_t column;
    std::string text;
    std::size_t storeIndex;
};

std::vector<std::string> wheelDiagram(const std::vector<const common::Store*>& stores,
                                      const std::optional<std::size_t>& winner, double rotationPhase) {
    std::vector<std::vector<int>> sectors(WHEEL_HEIGHT, std::vector<int>(WHEEL_WIDTH, -1));
    const double centerX = static_cast<double>(WHEEL_WIDTH - 1) / 2.0;
    const double centerY = static_cast<double>(WHEEL_HEIGHT - 1) / 2.0;
    const double radiusX = centerX - 0.5;
    const double radiusY = centerY - 0.5;
    const double sectorWidth = TWO_PI / static_cast<double>(stores.size());

    for (std::size_t row = 0; row < WHEEL_HEIGHT; ++row) {
        for (std::size_t column = 0; column < WHEEL_WIDTH; ++column) {
            const double dx = (static_cast<double>(column) - centerX) / radiusX;
            const double dy = (static_cast<double>(row) - centerY) / radiusY;
            if (dx * dx + dy * dy > 1.0) {
                continue;
            }
            double angle = std::fmod(std::atan2(dy, dx) + rotationPhase, TWO_PI);
            if (angle < 0.0) {
                angle += TWO_PI;
            }
            sectors[row][column] =
                std::min(stores.size() - 1, static_cast<std::size_t>(angle / sectorWidth));
        }
    }

    std::vector<std::vector<WheelLabel>> labels(WHEEL_HEIGHT);
    for (std::size_t i = 0; i < stores.size(); ++i) {
        const double angle = (static_cast<double>(i) + 0.5) * sectorWidth - rotationPhase;
        const std::string text = ui::fit(stores[i]->name, 6);
        const std::size_t width = ui::displayWidth(text);
        const double labelX = centerX + std::cos(angle) * radiusX * 0.62;
        const double labelY = centerY + std::sin(angle) * radiusY * 0.62;
        std::size_t row = static_cast<std::size_t>(
            std::clamp(std::lround(labelY), 0L, static_cast<long>(WHEEL_HEIGHT - 1)));
        const long startColumn = std::lround(labelX - static_cast<double>(width) / 2.0);
        const std::size_t column = static_cast<std::size_t>(
            std::clamp(startColumn, 0L, static_cast<long>(WHEEL_WIDTH - width)));
        if (row == WHEEL_HEIGHT / 2) {
            --row;
        }
        labels[row].push_back({column, text, i});
    }

    std::vector<std::string> diagram;
    for (std::size_t row = 0; row < WHEEL_HEIGHT; ++row) {
        std::sort(labels[row].begin(), labels[row].end(),
                  [](const WheelLabel& left, const WheelLabel& right) { return left.column < right.column; });
        std::string line;
        int currentBackground = -1;
        std::size_t labelIndex = 0;
        for (std::size_t column = 0; column < WHEEL_WIDTH;) {
            while (labelIndex < labels[row].size() && labels[row][labelIndex].column < column) {
                ++labelIndex;
            }
            if (row == WHEEL_HEIGHT / 2 && column == (WHEEL_WIDTH - CENTER_LABEL_WIDTH) / 2) {
                const std::string centerText = ui::center(
                    winner ? "🎉 " + ui::t("中選", "Winner") : ui::t("輸入 1 開始轉動", "Press 1 to spin"),
                    CENTER_LABEL_WIDTH);
                line += "\x1b[1;38;5;231;48;5;" + std::to_string(CENTER_BACKGROUND) + "m" + centerText +
                        ui::color::BASE;
                currentBackground = -1;
                column += CENTER_LABEL_WIDTH;
                continue;
            }
            if (labelIndex < labels[row].size() && column == labels[row][labelIndex].column) {
                const WheelLabel& label = labels[row][labelIndex++];
                const int background = sectorBackground(label.storeIndex, winner);
                line += "\x1b[1;38;5;16;48;5;" + std::to_string(background) + "m" + label.text +
                        ui::color::BASE;
                currentBackground = -1;
                column += ui::displayWidth(label.text);
                continue;
            }

            const int storeIndex = sectors[row][column];
            const int background = storeIndex < 0 ? 231 : sectorBackground(static_cast<std::size_t>(storeIndex), winner);
            if (background != currentBackground) {
                line += "\x1b[48;5;" + std::to_string(background) + "m";
                currentBackground = background;
            }
            line.push_back(' ');
            ++column;
        }
        line += ui::color::BASE;
        if (row == WHEEL_HEIGHT / 2) {
            line += " " + ui::paint("◀", ui::color::RED);
        }
        diagram.push_back(ui::center(line, ui::screenWidth() - 4));
    }
    return diagram;
}

ui::Block wheelContent(const std::string& category, const std::vector<const common::Store*>& stores,
                       const std::optional<std::size_t>& winner, bool spinning, double rotationPhase) {
    ui::Block content = {ui::t("類別：", "Category: ") + categoryLabel(category), ""};
    const std::vector<std::string> diagram = wheelDiagram(stores, winner, rotationPhase);
    content.insert(content.end(), diagram.begin(), diagram.end());
    content.push_back("");

    for (std::size_t i = 0; i < stores.size(); ++i) {
        const bool isWinner = winner && *winner == i;
        const std::string label = ui::paint(std::to_string(i + 1) + ". ",
                                            isWinner ? ui::color::YELLOW : sectorColor(i));
        content.push_back(label + stores[i]->name);
    }

    if (winner && !spinning) {
        content.push_back("");
        content.push_back("🎉🎊👏 " + ui::t("抽中：", "Winner: ") +
                          ui::paint(stores[*winner]->name, ui::color::YELLOW));
    } else if (spinning) {
        content.push_back("");
        content.push_back(ui::paint("🎡 " + ui::t("轉動中…", "Spinning..."), ui::color::BOLD));
    }
    return content;
}

double rotationForWinner(std::size_t winner, std::size_t storeCount) {
    return (static_cast<double>(winner) + 0.5) * TWO_PI / static_cast<double>(storeCount);
}

std::size_t randomIndex(std::size_t count) {
    static std::mt19937_64 engine(std::random_device{}());
    std::uniform_int_distribution<std::size_t> distribution(0, count - 1);
    return distribution(engine);
}

void drawAnimationFrame(ui::Io& io, const std::string& category,
                        const std::vector<const common::Store*>& stores, double rotationPhase,
                        const std::optional<std::size_t>& winner) {
    const ui::Block content = wheelContent(category, stores, winner, true, rotationPhase);
    const ui::Block frame = ui::box(content, ui::screenWidth(), ui::color::LINE, "🎰 " + ui::t("美食轉盤", "Food roulette"));
    io.out << "\x1b[H" << ui::color::BASE;
    for (const std::string& line : frame) {
        io.out << line << '\n';
    }
    io.out << std::flush;
}

void animateSpin(ui::Io& io, const std::string& category,
                 const std::vector<const common::Store*>& stores, std::size_t winner) {
    if (!ui::animationsEnabled()) {
        return;
    }

    constexpr double TOTAL_ROTATION = 5.0 * TWO_PI + 1.25;
    const double finalPhase = rotationForWinner(winner, stores.size());
    ui::clearScreen(io.out);
    for (std::size_t frame = 0; frame < ANIMATION_FRAMES; ++frame) {
        const double progress = static_cast<double>(frame) / static_cast<double>(ANIMATION_FRAMES - 1);
        const double remaining = 1.0 - progress;
        const double rotationPhase = finalPhase - TOTAL_ROTATION * remaining * remaining;
        const std::optional<std::size_t> finalWinner =
            frame + 1 == ANIMATION_FRAMES ? std::optional<std::size_t>(winner) : std::nullopt;
        drawAnimationFrame(io, category, stores, rotationPhase, finalWinner);

        const auto delay = std::chrono::milliseconds(FRAME_DELAY_START_MS +
                                                     static_cast<int>(frame) * FRAME_DELAY_STEP_MS);
        ui::sleepFor(std::chrono::duration_cast<std::chrono::microseconds>(delay));
    }
}

void resetCategory(ViewState& state) {
    state.category.clear();
    state.stores.clear();
    state.winner.reset();
    state.choosingAfterDecline = false;
    state.notice.clear();
}

}  // namespace

void runRoulette(ui::Io& io, const std::vector<common::Store>& stores, const StoreOpener& openStore) {
    ViewState state;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        if (!state.category.empty()) {
            // 每次重畫都用最新的菜單重新算（直接按 Enter 重新整理後，舊的店家指標不能再用）
            state.stores = eligibleStores(stores, state.category);
            if (state.stores.empty()) {
                resetCategory(state);
                state.notice = ui::t("這個類別目前沒有可點餐的店家，請選其他類別。",
                                     "No stores with available items in this category. Choose another.");
            } else if (state.winner) {
                const auto found = std::find_if(state.stores.begin(), state.stores.end(),
                                                [&state](const common::Store* store) { return store->id == state.winnerId; });
                if (found == state.stores.end()) {
                    state.winner.reset();  // 抽中的店剛下架或售完：回到可以重新轉的狀態
                    state.choosingAfterDecline = false;
                } else {
                    state.winner = static_cast<std::size_t>(found - state.stores.begin());
                }
            }
        }
        if (state.category.empty()) {
            ui::Block content;
            if (!state.notice.empty()) {
                content.push_back(ui::paint(state.notice, ui::color::YELLOW));
                content.push_back("");
            }
            content.push_back(ui::t("請選擇美食類別：", "Choose a food category:"));
            for (const std::string& category : menu::categories()) {
                const std::string key = keys.add([&state, &stores, category](ui::Io&) {
                    state.stores = eligibleStores(stores, category);
                    if (state.stores.empty()) {
                        state.notice = ui::t("這個類別目前沒有可點餐的店家，請選其他類別。",
                                             "No stores with available items in this category. Choose another.");
                        return;
                    }
                    state.category = category;
                    state.winner.reset();
                    state.choosingAfterDecline = false;
                    state.notice.clear();
                });
                content.push_back(key + " " + categoryLabel(category));
            }
            return ui::box(content, ui::screenWidth(), ui::color::LINE, ui::t("🎰 美食轉盤", "🎰 Food roulette"));
        }

        const double rotationPhase =
            state.winner ? rotationForWinner(*state.winner, state.stores.size()) : 0.0;
        ui::Block content = wheelContent(state.category, state.stores, state.winner, false, rotationPhase);
        if (!state.winner) {
            const std::string spinKey = keys.add([&state, &io](ui::Io&) {
                const std::size_t winner = randomIndex(state.stores.size());
                animateSpin(io, state.category, state.stores, winner);
                io.out << '\a' << std::flush;
                state.winner = winner;
                state.winnerId = state.stores[winner]->id;
            });
            content.push_back("");
            content.push_back(spinKey + " " + ui::t("開始轉動", "Spin"));

            const std::string categoryKey = keys.add([&state](ui::Io&) { resetCategory(state); });
            content.push_back(categoryKey + " " + ui::t("重新選類別", "Choose another category"));
        } else if (!state.choosingAfterDecline) {
            const std::string openKey = keys.add([&state, &io, &openStore](ui::Io&) {
                openStore(io, state.stores[*state.winner]->name);
            });
            content.push_back("");
            content.push_back(ui::t("要前往這家店的菜單嗎？", "Open this store's menu?"));
            content.push_back(openKey + " " + ui::t("是，前往菜單", "Yes, open menu"));
            const std::string declineKey = keys.add([&state](ui::Io&) { state.choosingAfterDecline = true; });
            content.push_back(declineKey + " " + ui::t("否", "No"));
        } else {
            content.push_back("");
            content.push_back(ui::t("接下來要怎麼做？", "What would you like to do next?"));
            const std::string rerollKey = keys.add([&state](ui::Io&) {
                state.winner.reset();
                state.choosingAfterDecline = false;
            });
            content.push_back(rerollKey + " " + ui::t("在此類別重新抽一次", "Spin this category again"));
            const std::string categoryKey = keys.add([&state](ui::Io&) { resetCategory(state); });
            content.push_back(categoryKey + " " + ui::t("重新選擇類別", "Choose another category"));
        }
        return ui::box(content, ui::screenWidth(), ui::color::LINE, "🎰 " + ui::t("美食轉盤", "Food roulette"));
    }, {"美食轉盤", "Food roulette"});
}

void registerRouletteFeature() {
    ui::registerFeature(ui::Feature::Roulette, [](ui::Io& io) {
        runRoulette(io, menu::catalog().stores(), [](ui::Io& featureIo, const std::string& storeName) {
            ui::openFeature(featureIo, ui::Feature::Menu, storeName);
        });
    });
}

}  // namespace roulette
