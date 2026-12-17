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

constexpr std::array<const char*, 7> SECTOR_COLORS = {
    ui::color::BLUE, ui::color::GREEN, ui::color::MAGENTA, ui::color::CYAN,
    ui::color::RED,  ui::color::GRAY,  ui::color::LINE,
};
constexpr std::size_t WHEEL_ROWS = 7;
constexpr std::size_t ANIMATION_FRAMES = 24;
constexpr int FRAME_DELAY_START_MS = 80;
constexpr int FRAME_DELAY_STEP_MS = 18;

struct ViewState {
    std::string category;
    std::vector<const common::Store*> stores;
    std::optional<std::size_t> winner;
    bool choosingAfterDecline = false;
    std::string notice;
};

const char* sectorColor(std::size_t index) {
    return SECTOR_COLORS[index % SECTOR_COLORS.size()];
}

std::string categoryLabel(const std::string& category) {
    return ui::t(category, filter::categoryEnglish(category));
}

std::string sectorLabel(std::size_t index, const std::optional<std::size_t>& highlighted) {
    const bool isHighlighted = highlighted && *highlighted == index;
    const std::string marker = isHighlighted ? "★" : "◆";
    return ui::paint(marker + std::to_string(index + 1),
                     isHighlighted ? ui::color::YELLOW : sectorColor(index));
}

ui::Block wheelDiagram(const std::vector<const common::Store*>& stores,
                       const std::optional<std::size_t>& highlighted) {
    struct Marker {
        std::size_t column;
        std::string text;
    };

    const double centerColumn = static_cast<double>(ui::screenWidth()) / 2.0;
    const double radiusX = std::min(22.0, centerColumn - 6.0);
    constexpr double RADIUS_Y = 3.0;
    constexpr double PI = 3.14159265358979323846;
    std::array<std::vector<Marker>, WHEEL_ROWS> rows;

    for (std::size_t i = 0; i < stores.size(); ++i) {
        const double angle = -PI / 2.0 + 2.0 * PI * static_cast<double>(i) /
                                                static_cast<double>(stores.size());
        const std::size_t row = static_cast<std::size_t>(
            std::lround(3.0 + RADIUS_Y * std::sin(angle)));
        const std::size_t column = static_cast<std::size_t>(
            std::lround(centerColumn + radiusX * std::cos(angle)));
        rows[row].push_back({column, sectorLabel(i, highlighted)});
    }

    const std::size_t center = static_cast<std::size_t>(std::lround(centerColumn));
    rows[WHEEL_ROWS / 2].push_back({center - 1, ui::paint("🎡", ui::color::BOLD)});

    ui::Block diagram;
    for (std::vector<Marker>& row : rows) {
        std::sort(row.begin(), row.end(), [](const Marker& left, const Marker& right) {
            return left.column < right.column;
        });
        std::string line;
        std::size_t column = 0;
        for (const Marker& marker : row) {
            const std::size_t nextColumn = std::max(marker.column, column);
            line.append(nextColumn - column, ' ');
            line += marker.text;
            column = nextColumn + ui::displayWidth(marker.text);
        }
        diagram.push_back(std::move(line));
    }
    return diagram;
}

ui::Block wheelContent(const std::string& category, const std::vector<const common::Store*>& stores,
                       const std::optional<std::size_t>& highlighted, bool spinning) {
    ui::Block content = {ui::t("類別：", "Category: ") + categoryLabel(category), ""};
    const ui::Block diagram = wheelDiagram(stores, highlighted);
    content.insert(content.end(), diagram.begin(), diagram.end());
    content.push_back("");

    for (std::size_t i = 0; i < stores.size(); ++i) {
        const bool isWinner = highlighted && *highlighted == i;
        const std::string label = ui::paint(std::to_string(i + 1) + ". ",
                                            isWinner ? ui::color::YELLOW : sectorColor(i));
        content.push_back(label + stores[i]->name);
    }

    if (highlighted && !spinning) {
        content.push_back("");
        content.push_back("🎉🎊👏 " + ui::t("抽中：", "Winner: ") +
                          ui::paint(stores[*highlighted]->name, ui::color::YELLOW));
    } else if (spinning) {
        content.push_back("");
        content.push_back(ui::paint("🎡 " + ui::t("轉動中…", "Spinning..."), ui::color::BOLD));
    }
    return content;
}

std::size_t randomIndex(std::size_t count) {
    static std::mt19937_64 engine(std::random_device{}());
    std::uniform_int_distribution<std::size_t> distribution(0, count - 1);
    return distribution(engine);
}

void drawAnimationFrame(ui::Io& io, const std::string& category,
                        const std::vector<const common::Store*>& stores, std::size_t highlighted) {
    const ui::Block content = wheelContent(category, stores, highlighted, true);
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

    ui::clearScreen(io.out);
    for (std::size_t frame = 0; frame < ANIMATION_FRAMES; ++frame) {
        const std::size_t remainingMoves = ANIMATION_FRAMES - 1 - frame;
        const std::size_t offset = remainingMoves % stores.size();
        const std::size_t highlighted = (winner + stores.size() - offset) % stores.size();
        drawAnimationFrame(io, category, stores, highlighted);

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

        ui::Block content = wheelContent(state.category, state.stores, state.winner, false);
        if (!state.winner) {
            const std::string spinKey = keys.add([&state, &io](ui::Io&) {
                const std::size_t winner = randomIndex(state.stores.size());
                animateSpin(io, state.category, state.stores, winner);
                io.out << '\a' << std::flush;
                state.winner = winner;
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
