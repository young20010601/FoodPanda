#include <algorithm>
#include <chrono>
#include <functional>
#include <optional>
#include <set>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "ui/app.h"
#include "ui/features.h"
#include "ui/widgets.h"

namespace {

// 取出每一行的橘色號碼（每行一個 vector，由左到右）
std::vector<std::vector<int>> buttonNumbers(const ui::Block& screen) {
    const std::string yellow = ui::color::KEY;
    std::vector<std::vector<int>> rows;
    for (const auto& line : screen) {
        std::vector<int> numbers;
        for (auto pos = line.find(yellow); pos != std::string::npos; pos = line.find(yellow, pos + 1)) {
            std::size_t end = pos + yellow.size();
            std::string digits;
            while (end < line.size() && line[end] >= '0' && line[end] <= '9') {
                digits += line[end++];
            }
            if (!digits.empty()) {
                numbers.push_back(std::stoi(digits));
            }
        }
        rows.push_back(numbers);
    }
    return rows;
}

// 按下畫面上每一個按鈕，記錄被開啟的功能
std::set<ui::Feature> pressAll(ui::Block (*render)(ui::Hotkeys&), const std::vector<ui::Feature>& features) {
    std::set<ui::Feature> opened;
    for (const auto f : features) {
        ui::registerFeature(f, [&opened, f](ui::Io&) { opened.insert(f); });
    }
    ui::Hotkeys keys;
    render(keys);
    std::istringstream in;
    std::ostringstream out;
    ui::Io io{in, out};
    for (int i = 1; i <= static_cast<int>(keys.size()); ++i) {
        keys.press(io, i);
    }
    return opened;
}

}  // namespace

TEST(DisplayWidthTest, CountsCjkAndEmojiAsTwo) {
    EXPECT_EQ(ui::displayWidth("abc"), 3u);
    EXPECT_EQ(ui::displayWidth("菜單"), 4u);
    EXPECT_EQ(ui::displayWidth("A餐"), 3u);
    EXPECT_EQ(ui::displayWidth("🛒"), 2u);
    EXPECT_EQ(ui::displayWidth("⭐"), 2u);
    EXPECT_EQ(ui::displayWidth("╭─╮"), 3u);
    EXPECT_EQ(ui::displayWidth(""), 0u);
}

// 程式會印出的符號在 Windows Terminal 和 VS Code 終端機上的寬度
TEST(DisplayWidthTest, SymbolsMatchTerminalWidths) {
    EXPECT_EQ(ui::displayWidth("➕"), 2u);  // emoji 樣式的加號
    EXPECT_EQ(ui::displayWidth("➖➗"), 4u);
    EXPECT_EQ(ui::displayWidth("✍️"), 2u);  // 1 格的 ✍ 加上 U+FE0F 變成 2 格 emoji
    EXPECT_EQ(ui::displayWidth("⭐️"), 2u);  // 本來就 2 格，U+FE0F 不再加
    EXPECT_EQ(ui::displayWidth("✍"), 1u);
    // 寬度不明確的符號（方框、…、·、→、★）在 Windows Terminal 算 1 格
    EXPECT_EQ(ui::displayWidth("─│╭╮╰╯…·→←★☆×▀▄█"), 16u);
    // 截斷時 ✍️ 整個算 2 格
    EXPECT_EQ(ui::fit("✍️寫評論", 5), "✍️寫…");
}

TEST(DisplayWidthTest, IgnoresAnsiCodes) {
    EXPECT_EQ(ui::displayWidth(ui::paint("訂單", ui::color::RED)), 4u);
    EXPECT_EQ(ui::displayWidth(ui::paint("訂單", "\x1b[1;97;45m")), 4u);
}

TEST(TextLayoutTest, PadCenterFit) {
    EXPECT_EQ(ui::padRight("餐", 4), "餐  ");
    EXPECT_EQ(ui::padRight("abcdef", 3), "abcdef");
    EXPECT_EQ(ui::center("ab", 6), "  ab  ");
    EXPECT_EQ(ui::fit("椰林雞腿便當", 7), "椰林雞…");
    EXPECT_EQ(ui::fit("短", 7), "短");
    EXPECT_LE(ui::displayWidth(ui::fit("椰林雞腿便當", 6)), 6u);
}

TEST(BoxTest, AllLinesHaveBoxWidth) {
    const ui::Block b = ui::box({"雞腿便當", ui::paint("$100", ui::color::RED), ""}, 20, ui::color::GRAY, "標題");
    ASSERT_EQ(b.size(), 5u);
    for (const auto& line : b) {
        EXPECT_EQ(ui::displayWidth(line), 20u) << line;
    }
}

TEST(BoxTest, SplitsLinesContainingNewlines) {
    // renderTable 回傳整張表（每行結尾有換行），放進框裡要一行一行包框，不能多一行空白
    const ui::Block b = ui::box({"上", ui::renderTable({"a"}, {{"1"}}), "下"}, 20, ui::color::GRAY);
    ASSERT_EQ(b.size(), 9u);
    EXPECT_NE(b[2].find("+---+"), std::string::npos);
    EXPECT_NE(b[7].find("下"), std::string::npos);
    for (const auto& line : b) {
        EXPECT_EQ(line.find('\n'), std::string::npos);
        EXPECT_EQ(ui::displayWidth(line), 20u) << line;
    }
}

TEST(BesideTest, AlignsBlocksOfDifferentHeight) {
    const ui::Block joined = ui::beside({{"中文", "a"}, {"x"}}, 2);
    ASSERT_EQ(joined.size(), 2u);
    EXPECT_EQ(joined[0], "中文  x");
    EXPECT_EQ(joined[1], "a     ");
}

TEST(RenderTableTest, AlignsChineseColumns) {
    const std::string table = ui::renderTable({"品項", "價格"}, {{"雞腿便當", "100"}, {"Tea", "30"}});
    std::istringstream lines(table);
    std::string line;
    std::size_t width = 0;
    while (std::getline(lines, line)) {
        if (width == 0) {
            width = ui::displayWidth(line);
        }
        EXPECT_EQ(ui::displayWidth(line), width) << line;
    }
}

TEST(UiReadLineTest, ShowsPromptAndReadsLine) {
    std::istringstream in("你好\r\n");
    std::ostringstream out;
    ui::Io io{in, out};
    EXPECT_EQ(ui::readLine(io, "提示 > "), "你好");
    EXPECT_EQ(out.str(), "提示 > ");
    EXPECT_EQ(ui::readLine(io, ""), std::nullopt);
}

TEST(RunScreenTest, PressesNumberedButtonsAndExits) {
    std::istringstream in("abc\n9\n2\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    int first = 0;
    int second = 0;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        return ui::Block{keys.add([&](ui::Io&) { ++first; }) + " 一", keys.add([&](ui::Io&) { ++second; }) + " 二"};
    });
    EXPECT_EQ(first, 0);
    EXPECT_EQ(second, 1);
    EXPECT_NE(out.str().find("沒有這個號碼"), std::string::npos);
}

TEST(RunScreenTest, LetterLTogglesLanguage) {
    std::istringstream in("L\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::setLang(ui::Lang::Zh);
    ui::runScreen(io, [](ui::Hotkeys&) { return ui::Block{}; });
    EXPECT_EQ(ui::lang(), ui::Lang::En);
    ui::setLang(ui::Lang::Zh);
}

// 有 onText 的畫面（例如搜尋）：文字去掉前後空白交給 onText，數字照樣是按鈕，只有剛好一個 L 切換語言
TEST(RunScreenTest, OnTextReceivesTextAndNumbersStayButtons) {
    ui::setLang(ui::Lang::Zh);
    std::istringstream in("  Lemon \n\n1\nl\n85度C\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::vector<std::string> texts;
    int pressed = 0;
    ui::runScreen(
        io, [&](ui::Hotkeys& keys) { return ui::Block{keys.add([&](ui::Io&) { ++pressed; }) + " 一"}; }, {},
        [&](ui::Io&, const std::string& text) { texts.push_back(text); });
    EXPECT_EQ(texts, (std::vector<std::string>{"Lemon", "", "85度C"}));
    EXPECT_EQ(pressed, 1);
    EXPECT_EQ(ui::lang(), ui::Lang::En);  // 只有那行「l」切換語言
    EXPECT_NE(out.str().find("輸入關鍵字或號碼後按 Enter"), std::string::npos);
    EXPECT_EQ(out.str().find("沒有這個號碼"), std::string::npos);
    ui::setLang(ui::Lang::Zh);
}

TEST(RunScreenTest, WithoutOnTextKeepsNumberPromptAndLetterL) {
    ui::setLang(ui::Lang::Zh);
    std::istringstream in("Lemon\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runScreen(io, [](ui::Hotkeys&) { return ui::Block{}; });
    EXPECT_EQ(ui::lang(), ui::Lang::En);  // 沒有 onText：開頭是 L 就切換語言，跟以前一樣
    EXPECT_NE(out.str().find("輸入號碼後按 Enter"), std::string::npos);
    ui::setLang(ui::Lang::Zh);
}

TEST(FeatureTest, UnregisteredShowsComingSoonWithItem) {
    ui::setLang(ui::Lang::Zh);  // 下面檢查中文字，不依賴其他測試留下的語言
    std::istringstream in("\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::openFeature(io, ui::Feature::Partners, "醉月拉麵");
    EXPECT_NE(out.str().find("還沒開放"), std::string::npos);
    EXPECT_NE(out.str().find("醉月拉麵"), std::string::npos);
    EXPECT_EQ(ui::selectedItem(), "醉月拉麵");
}

// 「為你推薦 → 看全部」打開店家清單（Feature::Menu），首頁沒有 Feature::Recommend 的入口
TEST(FrontendTest, EveryFrontFeatureIsOnTheHomeScreen) {
    const std::vector<ui::Feature> front = {
        ui::Feature::Register,       ui::Feature::Search,       ui::Feature::Menu,
        ui::Feature::Filter,         ui::Feature::Reviews,
        ui::Feature::Favorites,      ui::Feature::Partners,     ui::Feature::Roulette,
        ui::Feature::Distance,       ui::Feature::DeptRanking,  ui::Feature::AbandonedDeals,
        ui::Feature::Cart,           ui::Feature::MergeOrder,   ui::Feature::Discount,
        ui::Feature::Payment,        ui::Feature::PlaceOrder,   ui::Feature::OrderHistory,
        ui::Feature::DeliveryMap,    ui::Feature::PickupReminder, ui::Feature::ScheduledOrder,
        ui::Feature::Complaint,      ui::Feature::StoreChat,
    };
    EXPECT_EQ(pressAll(ui::renderFrontend, front).size(), front.size());
}

TEST(BackendTest, EveryBackFeatureIsOnTheDashboard) {
    const std::vector<ui::Feature> back = {
        ui::Feature::AcceptOrders, ui::Feature::StoreOrders,  ui::Feature::PrepTime,
        ui::Feature::OrderNotes,   ui::Feature::MenuEdit,     ui::Feature::ReplyReviews,
        ui::Feature::CustomerChat, ui::Feature::RefundReview, ui::Feature::Blacklist,
        ui::Feature::Ads,          ui::Feature::FinanceReport,
    };
    ui::setBackendAccessHandlers([](ui::Io&) { return true; }, [] {});
    EXPECT_EQ(pressAll(ui::renderBackend, back).size(), back.size());
    ui::setBackendAccessHandlers({}, {});
}

// 首頁（runHome）每次畫之前都會先呼叫 addDataRefresher 加入的函式（各模組在這裡重新讀資料檔）
TEST(HomeTest, RefreshersRunBeforeEachHomeRender) {
    static int calls = 0;  // static：refresher 會一直留在清單裡，之後的測試呼叫到也不會碰到已經結束的變數
    calls = 0;
    ui::addDataRefresher([] { ++calls; });
    ui::setAnimationsEnabled(false);
    int renders = 0;
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runHome(io, [&](ui::Hotkeys&) {
        ++renders;
        EXPECT_EQ(calls, renders);  // 畫之前已經讀過
        return ui::Block{"首頁"};
    }, {"首頁", "Home"});
    ui::setAnimationsEnabled(true);
    EXPECT_EQ(renders, 1);
    EXPECT_EQ(calls, 1);
}

TEST(BackendTest, RatingCardUsesCounters) {
    ui::setLang(ui::Lang::Zh);
    const auto screenText = [] {
        ui::Hotkeys keys;
        std::string text;
        for (const auto& line : ui::renderBackend(keys)) {
            text += line + '\n';
        }
        return text;
    };
    // 沒設定時沿用示範資料
    EXPECT_NE(screenText().find("3 則評論待回覆"), std::string::npos);

    ui::setRatingCounter([] { return 43; });
    ui::setPendingReviewCounter([] { return 2; });
    std::string text = screenText();
    EXPECT_NE(text.find("4.3"), std::string::npos);
    EXPECT_NE(text.find("2 則評論待回覆"), std::string::npos);

    // 評分 0 代表沒有評論，不顯示 0.0
    ui::setRatingCounter([] { return 0; });
    ui::setPendingReviewCounter([] { return 0; });
    text = screenText();
    EXPECT_NE(text.find("尚無評論"), std::string::npos);
    EXPECT_EQ(text.find("0.0"), std::string::npos);
    EXPECT_NE(text.find("0 則評論待回覆"), std::string::npos);

    ui::setRatingCounter({});
    ui::setPendingReviewCounter({});
    EXPECT_NE(screenText().find("4.8"), std::string::npos);
}

TEST(BackendTest, RefundCardUsesCounter) {
    ui::setLang(ui::Lang::Zh);
    const auto screenText = [] {
        ui::Hotkeys keys;
        std::string text;
        for (const auto& line : ui::renderBackend(keys)) {
            text += line + '\n';
        }
        return text;
    };
    EXPECT_NE(screenText().find("1 件待審核"), std::string::npos);  // 沒設定時沿用示範資料
    ui::setPendingRefundCounter([] { return 7; });
    EXPECT_NE(screenText().find("7 件待審核"), std::string::npos);
    ui::setPendingRefundCounter({});
    EXPECT_NE(screenText().find("1 件待審核"), std::string::npos);
}

TEST(BackendTest, MessageCardUsesCounter) {
    ui::setLang(ui::Lang::Zh);
    const auto screenText = [] {
        ui::Hotkeys keys;
        std::string text;
        for (const auto& line : ui::renderBackend(keys)) {
            text += line + '\n';
        }
        return text;
    };
    EXPECT_NE(screenText().find("2 則未讀"), std::string::npos);  // 沒設定時沿用示範資料
    ui::setUnreadMessageCounter([] { return 5; });
    EXPECT_NE(screenText().find("5 則未讀"), std::string::npos);
    ui::setUnreadMessageCounter({});
    EXPECT_NE(screenText().find("2 則未讀"), std::string::npos);
}

TEST(FrontendTest, StoreMessageButtonShowsCustomerUnreadCount) {
    ui::setLang(ui::Lang::Zh);
    const auto screenText = [] {
        ui::Hotkeys keys;
        std::string text;
        for (const auto& line : ui::renderFrontend(keys)) {
            text += line + '\n';
        }
        return text;
    };
    // 沒設定 counter 或沒有未讀：只有圖示，沒有紅字數字
    EXPECT_NE(screenText().find("店家訊息"), std::string::npos);
    EXPECT_EQ(screenText().find("📩" + std::string(ui::color::RED)), std::string::npos);
    ui::setCustomerUnreadMessageCounter([] { return 0; });
    EXPECT_EQ(screenText().find("📩" + std::string(ui::color::RED)), std::string::npos);
    ui::setCustomerUnreadMessageCounter([] { return 3; });
    EXPECT_NE(screenText().find("📩" + std::string(ui::color::RED) + "3"), std::string::npos);
    ui::setCustomerUnreadMessageCounter({});
}

TEST(BackendTest, PendingOrdersOrderCountAndLowStockUseProviders) {
    ui::setLang(ui::Lang::Zh);
    const auto screenText = [] {
        ui::Hotkeys keys;
        std::string text;
        for (const auto& line : ui::renderBackend(keys)) {
            text += line + '\n';
        }
        return text;
    };
    ui::setPendingOrdersProvider([] {
        std::vector<ui::PendingOrder> rows;
        for (int id = 1; id <= 5; ++id) {
            rows.push_back({"#" + std::to_string(id), "測試餐點", 100, true, ""});
        }
        return rows;
    });
    ui::setOrderCountCounter([] { return 9; });
    ui::setLowStockProvider([] { return std::vector<std::string>{"白飯 剩 2"}; });
    std::string text = screenText();
    EXPECT_NE(text.find("待接訂單 (5)"), std::string::npos);  // 標題是總筆數
    EXPECT_NE(text.find("#3"), std::string::npos);
    EXPECT_EQ(text.find("#4"), std::string::npos);  // 最多畫 3 筆
    EXPECT_EQ(text.find("#1024"), std::string::npos);
    EXPECT_NE(text.find("9 單"), std::string::npos);
    EXPECT_NE(text.find("白飯 剩 2"), std::string::npos);

    ui::setPendingOrdersProvider([] { return std::vector<ui::PendingOrder>{}; });
    ui::setLowStockProvider([] { return std::vector<std::string>{}; });
    text = screenText();
    EXPECT_NE(text.find("目前沒有待接訂單"), std::string::npos);
    EXPECT_EQ(text.find("庫存不足"), std::string::npos);  // 沒有庫存不足就不顯示那一行

    // 取消後回到示範資料
    ui::setPendingOrdersProvider({});
    ui::setOrderCountCounter({});
    ui::setLowStockProvider({});
    text = screenText();
    EXPECT_NE(text.find("#1024"), std::string::npos);
    EXPECT_NE(text.find("58 單"), std::string::npos);
    EXPECT_NE(text.find("滷蛋 剩 3"), std::string::npos);
}

TEST(BackendAccessTest, MainBackendEntryAuthenticatesAndLogsOut) {
    int authenticationCalls = 0;
    int logoutCalls = 0;
    ui::setBackendAccessHandlers(
        [&](ui::Io&) {
            ++authenticationCalls;
            ui::setBackendStoreName("認證測試店");
            return true;
        },
        [&] {
            ++logoutCalls;
            ui::setBackendStoreName("");
        });

    std::istringstream input("2\n0\n0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    ui::runApp(io);

    EXPECT_EQ(authenticationCalls, 1);
    EXPECT_EQ(logoutCalls, 1);
    EXPECT_NE(output.str().find("認證測試店"), std::string::npos);
    ui::setBackendAccessHandlers({}, {});
}

TEST(BackendAccessTest, CancelledAuthenticationDoesNotOpenBackend) {
    int authenticationCalls = 0;
    int logoutCalls = 0;
    ui::setBackendAccessHandlers(
        [&](ui::Io&) {
            ++authenticationCalls;
            return false;
        },
        [&] { ++logoutCalls; });

    std::istringstream input("2\n0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    ui::runApp(io);

    EXPECT_EQ(authenticationCalls, 1);
    EXPECT_EQ(logoutCalls, 0);
    EXPECT_EQ(output.str().find("椰林雞腿便當"), std::string::npos);
    ui::setBackendAccessHandlers({}, {});
}

TEST(BackendAccessTest, EveryBackendFeatureRequiresAuthentication) {
    const std::vector<ui::Feature> backendFeatures = {
        ui::Feature::AcceptOrders, ui::Feature::StoreOrders,  ui::Feature::PrepTime,
        ui::Feature::OrderNotes,   ui::Feature::MenuEdit,     ui::Feature::ReplyReviews,
        ui::Feature::CustomerChat, ui::Feature::RefundReview, ui::Feature::Blacklist,
        ui::Feature::Ads,          ui::Feature::FinanceReport,
    };
    int authenticationCalls = 0;
    int logoutCalls = 0;
    ui::setBackendAccessHandlers(
        [&](ui::Io&) {
            ++authenticationCalls;
            return false;
        },
        [&] { ++logoutCalls; });

    std::istringstream input;
    std::ostringstream output;
    ui::Io io{input, output};
    for (const ui::Feature feature : backendFeatures) {
        ui::openFeature(io, feature);
    }

    EXPECT_EQ(authenticationCalls, static_cast<int>(backendFeatures.size()));
    EXPECT_EQ(logoutCalls, 0);
    ui::setBackendAccessHandlers({}, {});
}

TEST(BackendAccessTest, NestedBackendFeatureUsesExistingSession) {
    int authenticationCalls = 0;
    int logoutCalls = 0;
    int featureCalls = 0;
    ui::registerFeature(ui::Feature::MenuEdit, [&](ui::Io&) { ++featureCalls; });
    ui::setBackendAccessHandlers(
        [&](ui::Io&) {
            ++authenticationCalls;
            return true;
        },
        [&] { ++logoutCalls; });

    std::istringstream input;
    std::ostringstream output;
    ui::Io io{input, output};
    ui::runWithBackendAccess(io, [&](ui::Io& authorizedIo) { ui::openFeature(authorizedIo, ui::Feature::MenuEdit); });

    EXPECT_EQ(authenticationCalls, 1);
    EXPECT_EQ(featureCalls, 1);
    EXPECT_EQ(logoutCalls, 1);
    ui::registerFeature(ui::Feature::MenuEdit, [](ui::Io&) {});
    ui::setBackendAccessHandlers({}, {});
}

TEST(FrontendAccessTest, CustomerEntryAuthenticatesAndLogsOut) {
    int authenticationCalls = 0;
    int logoutCalls = 0;
    ui::setFrontendAccessHandlers(
        [&](ui::Io&) {
            ++authenticationCalls;
            return true;
        },
        [&] { ++logoutCalls; });

    std::istringstream input("1\n0\n0\n");  // 我是顧客 → 首頁 → 返回 → 離開
    std::ostringstream output;
    ui::Io io{input, output};
    ui::runApp(io);

    EXPECT_EQ(authenticationCalls, 1);
    EXPECT_EQ(logoutCalls, 1);
    EXPECT_NE(output.str().find("前台"), std::string::npos);
    ui::setFrontendAccessHandlers({}, {});
}

TEST(FrontendAccessTest, CancelledAuthenticationDoesNotOpenFrontend) {
    int logoutCalls = 0;
    bool frontendShown = false;
    ui::setFrontendAccessHandlers([](ui::Io&) { return false; }, [&] { ++logoutCalls; });

    std::istringstream input;
    std::ostringstream output;
    ui::Io io{input, output};
    ui::runWithFrontendAccess(io, [&](ui::Io&) { frontendShown = true; });

    EXPECT_FALSE(frontendShown);
    EXPECT_EQ(logoutCalls, 0);
    ui::setFrontendAccessHandlers({}, {});
}

TEST(FrontendAccessTest, NoHandlersMeansNoLogin) {
    bool frontendShown = false;
    std::istringstream input;
    std::ostringstream output;
    ui::Io io{input, output};
    ui::runWithFrontendAccess(io, [&](ui::Io&) { frontendShown = true; });
    EXPECT_TRUE(frontendShown);
}

TEST(LayoutTest, EveryNumberOnceAndLeftToRight) {
    for (const auto render : {ui::renderFrontend, ui::renderBackend}) {
        ui::Hotkeys keys;
        std::multiset<int> seen;
        for (const auto& row : buttonNumbers(render(keys))) {
            for (std::size_t i = 0; i < row.size(); ++i) {
                seen.insert(row[i]);
                if (i > 0) {
                    EXPECT_LT(row[i - 1], row[i]);  // 同一行由左往右遞增
                }
            }
        }
        ASSERT_EQ(seen.size(), keys.size());
        for (int n = 1; n <= static_cast<int>(keys.size()); ++n) {
            EXPECT_EQ(seen.count(n), 1u) << n;
        }
    }
}

TEST(LayoutTest, ScreensFitIn92Columns) {
    for (const auto lang : {ui::Lang::Zh, ui::Lang::En}) {
        ui::setLang(lang);
        for (const auto render : {ui::renderFrontend, ui::renderBackend}) {
            ui::Hotkeys keys;
            for (const auto& line : render(keys)) {
                EXPECT_LE(ui::displayWidth(line), 92u) << line;
            }
        }
    }
    ui::setLang(ui::Lang::Zh);
}

TEST(AppTest, NavigatesAndExitsOnEof) {
    // 入口 → 前台 → 按 16（第一張推薦店家卡）→ Enter → 返回 → 離開
    // 先放一張固定的卡片：其他模組（例如 menu）會把推薦卡換成真實店家，不能依賴測試執行順序
    ui::setRecommended({{"🍱", "椰林雞腿便當", 48, 320, 15, 10, 350, "滿 $150 折 $20"}});
    for (const auto f : {ui::Feature::Menu}) {
        ui::registerFeature(f, [](ui::Io& io) {
            io.out << "OPEN " << ui::selectedItem() << '\n';
        });
    }
    std::istringstream in("1\n16\n0\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runApp(io);
    EXPECT_NE(out.str().find("OPEN 椰林雞腿便當"), std::string::npos);
}

// ── 按下回饋 ──

namespace {

// 整個測試程式（包含組員模組的測試）都關掉動畫，不要真的停頓；
// 也關掉全螢幕，組員模組的測試輸出跟以前一樣（全螢幕的測試自己打開，見 FullScreenOn）
const bool noPressDelay = [] {
    ui::setAnimationsEnabled(false);
    ui::setFullScreenEnabled(false);
    ui::setPressDelay(std::chrono::milliseconds{0});
    return true;
}();

// 動畫被要求等待的時間（假的等待函式記在這裡，不會真的等）
std::vector<std::chrono::microseconds> waits;

// 測試動畫時暫時打開總開關，並換成只記錄等待時間的假函式；離開時都恢復
struct AnimationsOn {
    AnimationsOn() {
        waits.clear();
        ui::setSleeper([](std::chrono::microseconds duration) { waits.push_back(duration); });
        ui::setAnimationsEnabled(true);
    }
    ~AnimationsOn() {
        ui::setAnimationsEnabled(false);
        ui::setSleeper(nullptr);
    }
    AnimationsOn(const AnimationsOn&) = delete;
    AnimationsOn& operator=(const AnimationsOn&) = delete;
};

bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::vector<std::size_t> lineWidths(const ui::Block& screen) {
    std::vector<std::size_t> widths;
    for (const auto& line : screen) {
        widths.push_back(ui::displayWidth(line));
    }
    return widths;
}

}  // namespace

TEST(PressFeedbackTest, DelayCanBeChanged) {
    EXPECT_TRUE(noPressDelay);
    ui::setPressDelay(std::chrono::milliseconds{150});
    EXPECT_EQ(ui::pressDelay(), std::chrono::milliseconds{150});
    ui::setPressDelay(std::chrono::milliseconds{0});
    EXPECT_EQ(ui::pressDelay(), std::chrono::milliseconds{0});
}

TEST(PressFeedbackTest, HotkeysMarksOnlyPressedNumberWithSameWidth) {
    ui::Hotkeys keys;
    keys.setPressed(2);
    EXPECT_EQ(keys.nextNumber(), 1);
    const std::string first = keys.add([](ui::Io&) {});
    EXPECT_EQ(keys.nextNumber(), 2);
    const std::string second = keys.add([](ui::Io&) {});
    EXPECT_FALSE(keys.isPressed(1));
    EXPECT_TRUE(keys.isPressed(2));
    EXPECT_FALSE(contains(first, ui::color::KEY_PRESSED));
    EXPECT_TRUE(contains(second, ui::color::KEY_PRESSED));
    EXPECT_EQ(ui::displayWidth(first), 1u);
    EXPECT_EQ(ui::displayWidth(second), 1u);
    ui::Hotkeys none;
    EXPECT_FALSE(none.isPressed(0));
}

TEST(PressFeedbackTest, ShowsPressedNumberBeforeRunningAction) {
    const AnimationsOn on;
    std::istringstream in("1\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::string seenByAction;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        return ui::Block{keys.add([&](ui::Io&) { seenByAction = out.str(); }) + " 按我"};
    });
    // 動作執行的那一刻，畫面上已經畫過按下的號碼
    EXPECT_TRUE(contains(seenByAction, ui::color::KEY_PRESSED));
}

TEST(PressFeedbackTest, PressingCardTintsWholeCard) {
    const AnimationsOn on;
    std::istringstream in("1\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::string seenByAction;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        return ui::card(keys, [&](ui::Io&) { seenByAction = out.str(); }, {"", "🙋 卡片"}, 20, ui::color::LINE);
    });
    EXPECT_TRUE(contains(seenByAction, ui::color::PRESSED_BASE));
}

TEST(PressFeedbackTest, NoFeedbackForInvalidZeroOrL) {
    const AnimationsOn on;
    for (const std::string input : {"9\n0\n", "abc\n0\n", "\n0\n", "-1\n0\n", "0\n", "L\nL\n0\n"}) {
        std::istringstream in(input);
        std::ostringstream out;
        ui::Io io{in, out};
        int pressed = 0;
        ui::runScreen(io, [&](ui::Hotkeys& keys) {
            return ui::card(keys, [&](ui::Io&) { ++pressed; }, {"一"}, 20, ui::color::LINE);
        });
        EXPECT_EQ(pressed, 0) << input;
        EXPECT_FALSE(contains(out.str(), ui::color::KEY_PRESSED)) << input;
        EXPECT_FALSE(contains(out.str(), ui::color::PRESSED_BASE)) << input;
    }
    ui::setLang(ui::Lang::Zh);
}

TEST(PressFeedbackTest, CardPutsNumberWhereItWasAndKeepsWidth) {
    ui::Hotkeys keys;
    const ui::Block titled = ui::card(keys, [](ui::Io&) {}, {"內容"}, 20, ui::color::LINE, "標題");
    EXPECT_TRUE(contains(titled[0], ui::paint("1", ui::color::KEY) + " 標題"));
    const ui::Block plain = ui::card(keys, [](ui::Io&) {}, {"", "第一行"}, 20, ui::color::LINE);
    EXPECT_TRUE(contains(plain[2], ui::paint("2", ui::color::KEY) + " 第一行"));

    ui::Hotkeys pressedKeys;
    pressedKeys.setPressed(1);
    const ui::Block pressed = ui::card(pressedKeys, [](ui::Io&) {}, {"內容"}, 20, ui::color::LINE, "標題");
    EXPECT_EQ(lineWidths(pressed), lineWidths(titled));
    for (const auto& line : pressed) {
        EXPECT_EQ(line.rfind(ui::color::PRESSED_BASE, 0), 0u) << line;  // 行首就是淡橘底
        EXPECT_TRUE(line.ends_with(ui::color::BASE)) << line;            // 結尾回到白底，不會延伸到旁邊
    }
}

TEST(PressFeedbackTest, PressedScreensKeepLayout) {
    for (const auto lang : {ui::Lang::Zh, ui::Lang::En}) {
        ui::setLang(lang);
        for (const auto render : {ui::renderFrontend, ui::renderBackend}) {
            ui::Hotkeys keys;
            const ui::Block normal = render(keys);
            for (const auto& line : normal) {
                EXPECT_LE(ui::displayWidth(line), 92u) << line;
                EXPECT_FALSE(contains(line, ui::color::KEY_PRESSED)) << line;
                EXPECT_FALSE(contains(line, ui::color::PRESSED_BASE)) << line;
            }
            // 按下任何一個號碼，每一行的寬度都跟沒按時一樣，畫面不會位移
            for (int n = 1; n <= static_cast<int>(keys.size()); ++n) {
                ui::Hotkeys pressedKeys;
                pressedKeys.setPressed(n);
                const ui::Block pressed = render(pressedKeys);
                EXPECT_EQ(lineWidths(pressed), lineWidths(normal)) << n;
                std::string all;
                for (const auto& line : pressed) {
                    all += line;
                }
                EXPECT_TRUE(contains(all, ui::color::KEY_PRESSED)) << n;
            }
        }
    }
    ui::setLang(ui::Lang::Zh);
}

TEST(PressFeedbackTest, StoreCardTurnsPaleOrangeWhenPressed) {
    ui::setRecommended({{"🍱", "椰林雞腿便當", 48, 320, 15, 10, 350, "滿 $150 折 $20"}});
    // 找出店家卡的號碼：按下它時畫面要出現 PRESSED_BASE
    ui::Hotkeys keys;
    const ui::Block screen = ui::renderFrontend(keys);
    int cardNumber = 0;
    for (const auto& line : screen) {
        if (contains(line, "椰林雞腿便當") && contains(line, ui::color::KEY)) {
            const auto pos = line.find(ui::color::KEY) + std::string(ui::color::KEY).size();
            cardNumber = std::stoi(line.substr(pos));
            break;
        }
    }
    ASSERT_GT(cardNumber, 0);
    ui::Hotkeys pressedKeys;
    pressedKeys.setPressed(cardNumber);
    std::string all;
    for (const auto& line : ui::renderFrontend(pressedKeys)) {
        all += line;
    }
    EXPECT_TRUE(contains(all, ui::color::PRESSED_BASE));
}

// ── 頁面轉場 ──

namespace {

// 記錄 flush 次數：轉場每輸出一行就 flush 一次，用它判斷有沒有播轉場
class CountingBuf : public std::stringbuf {
public:
    int flushes = 0;

protected:
    int sync() override {
        ++flushes;
        return std::stringbuf::sync();
    }
};

struct ScreenRun {
    std::string output;
    int flushes = 0;
};

// 用 input 跑一次 runScreen，畫面是 3 行文字加一個按鈕（畫面總共 3 + 2 行說明列 = 5 行）
ScreenRun runThreeLines(const std::string& input, bool animations, const ui::Action& action = [](ui::Io&) {}) {
    std::optional<AnimationsOn> on;
    if (animations) {
        on.emplace();
    }
    std::istringstream in(input);
    CountingBuf buf;
    std::ostream out(&buf);
    ui::Io io{in, out};
    ui::runScreen(io, [&](ui::Hotkeys& keys) { return ui::Block{"第一行", "第二行", keys.add(action) + " 按鈕"}; });
    return {buf.str(), buf.flushes};
}

constexpr int SCREEN_LINES = 5;

}  // namespace

TEST(PageTransitionTest, AnimationsSwitchDefaultsOnAndTestsTurnItOff) {
    EXPECT_TRUE(noPressDelay);
    EXPECT_FALSE(ui::animationsEnabled());
    ui::setAnimationsEnabled(true);
    EXPECT_TRUE(ui::animationsEnabled());
    ui::setAnimationsEnabled(false);
}

TEST(PageTransitionTest, NewScreenIsDrawnLineByLine) {
    const auto off = runThreeLines("0\n", false);
    const auto on = runThreeLines("0\n", true);
    EXPECT_EQ(on.flushes - off.flushes, SCREEN_LINES);
    EXPECT_EQ(on.output, off.output);  // 轉場只差停頓，輸出完全一樣
}

TEST(PageTransitionTest, NoTransitionWhenRedrawingSameScreen) {
    // 輸入錯誤、切換語言後重畫同一個畫面：只有第一次進來有轉場
    const auto off = runThreeLines("9\nabc\nL\nL\n0\n", false);
    const auto on = runThreeLines("9\nabc\nL\nL\n0\n", true);
    EXPECT_EQ(on.flushes - off.flushes, SCREEN_LINES);
    EXPECT_EQ(on.output, off.output);
    ui::setLang(ui::Lang::Zh);
}

TEST(PageTransitionTest, NoTransitionAfterActionThatStaysOnScreen) {
    // 動作沒有換畫面（例如移除購物車餐點）：只多了按下回饋那一次 flush，重畫不播轉場
    const auto off = runThreeLines("1\n0\n", false);
    const auto on = runThreeLines("1\n0\n", true);
    EXPECT_EQ(on.flushes - off.flushes, SCREEN_LINES + 1);
}

TEST(PageTransitionTest, TransitionWhenComingBackFromAnotherScreen) {
    const ui::Action openOther = [](ui::Io& io) { ui::clearScreen(io.out); };
    const auto off = runThreeLines("1\n0\n", false, openOther);
    const auto on = runThreeLines("1\n0\n", true, openOther);
    // 進來一次、按下回饋一次、回來再一次
    EXPECT_EQ(on.flushes - off.flushes, SCREEN_LINES + 1 + SCREEN_LINES);
}

TEST(PageTransitionTest, SwitchAlsoTurnsOffPressFeedback) {
    const auto off = runThreeLines("1\n0\n", false);
    EXPECT_FALSE(contains(off.output, ui::color::KEY_PRESSED));
    const auto on = runThreeLines("1\n0\n", true);
    EXPECT_TRUE(contains(on.output, ui::color::KEY_PRESSED));
}

std::chrono::microseconds totalWait() {
    std::chrono::microseconds total{0};
    for (const auto wait : waits) {
        total += wait;
    }
    return total;
}

TEST(PageTransitionTest, EachLineWaitsAbout8Milliseconds) {
    runThreeLines("0\n", true);
    // runThreeLines 結束時 AnimationsOn 已恢復，但記錄還在
    EXPECT_EQ(waits, std::vector<std::chrono::microseconds>(SCREEN_LINES, std::chrono::milliseconds{8}));
}

TEST(PageTransitionTest, LongScreenWaitsAtMost200MillisecondsInTotal) {
    const AnimationsOn on;
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runScreen(io, [](ui::Hotkeys&) { return ui::Block(200, "行"); });
    ASSERT_EQ(waits.size(), 202u);  // 200 行 + 空白行 + 底部說明列
    for (const auto wait : waits) {
        EXPECT_GT(wait, std::chrono::microseconds{0});  // 行數多也還有轉場，只是每行停得比較短
        EXPECT_LE(wait, std::chrono::milliseconds{8});
    }
    EXPECT_LE(totalWait(), std::chrono::milliseconds{200});
    EXPECT_GE(totalWait(), std::chrono::milliseconds{190});
}

TEST(PageTransitionTest, WrongNumberRedrawWaitsZero) {
    const AnimationsOn on;
    std::istringstream in("9\nabc\n\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    int renders = 0;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        if (++renders == 2) {
            waits.clear();  // 第一次進來的轉場不算，只看輸入錯誤之後的重畫
        }
        return ui::Block{"第一行", keys.add([](ui::Io&) {}) + " 按鈕"};
    });
    EXPECT_EQ(renders, 4);
    EXPECT_EQ(totalWait(), std::chrono::microseconds{0});
}

TEST(PressFeedbackTest, PressWaitsPressDelayWithoutRealSleep) {
    const AnimationsOn on;
    ui::setPressDelay(std::chrono::milliseconds{150});
    std::istringstream in("1\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    int renders = 0;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        if (++renders == 2) {
            waits.clear();  // 第二次 render 就是按下回饋那次重畫
        }
        return ui::Block{keys.add([](ui::Io&) {}) + " 按鈕"};
    });
    ui::setPressDelay(std::chrono::milliseconds{0});
    // 按下回饋停 150 毫秒；動作沒換畫面，之後的重畫不播轉場
    EXPECT_EQ(waits, std::vector<std::chrono::microseconds>{std::chrono::milliseconds{150}});
}

// ── 開場動畫 ──

namespace {

std::string splashOutput() {
    std::ostringstream out;
    ui::playSplash(out);
    return out.str();
}

std::string runAppOutput(const std::string& input) {
    std::istringstream in(input);
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runApp(io);
    ui::setLang(ui::Lang::Zh);
    return out.str();
}

}  // namespace

TEST(SplashTest, NothingWhenAnimationsOff) {
    waits.clear();
    EXPECT_EQ(splashOutput(), "");
    EXPECT_TRUE(waits.empty());
    EXPECT_FALSE(contains(runAppOutput("0\n"), "NTU Food Order"));
}

TEST(SplashTest, FadesFromLightGrayToDarkInThreeSeconds) {
    const AnimationsOn on;
    const std::string out = splashOutput();
    // 20 格、每格 150 毫秒，總共 3000 毫秒
    EXPECT_EQ(waits, std::vector<std::chrono::microseconds>(20, std::chrono::milliseconds{150}));
    EXPECT_EQ(totalWait(), std::chrono::milliseconds{3000});
    // 依序取出每格用的灰階（每格 16 行，每行一個 \x1b[38;5;Nm）
    std::vector<int> frameGrays;
    int codes = 0;
    const std::string prefix = "\x1b[38;5;";
    for (auto pos = out.find(prefix); pos != std::string::npos; pos = out.find(prefix, pos + 1)) {
        const int gray = std::stoi(out.substr(pos + prefix.size()));
        if (codes++ % 16 == 0) {
            frameGrays.push_back(gray);
        } else {
            EXPECT_EQ(gray, frameGrays.back());  // 同一格每行同色
        }
    }
    EXPECT_EQ(codes, 20 * 16);
    ASSERT_EQ(frameGrays.size(), 20u);
    EXPECT_EQ(frameGrays.front(), 254);  // 淡灰
    EXPECT_EQ(frameGrays.back(), 235);   // 跟一般文字同色
    for (std::size_t i = 1; i < frameGrays.size(); ++i) {
        EXPECT_EQ(frameGrays[i], frameGrays[i - 1] - 1) << i;  // 每格深一階：相鄰不重複、變化最平順
    }
}

namespace {

const std::string CLEAR = std::string(ui::color::BASE) + "\x1b[2J\x1b[3J\x1b[H";
// 開場結束：先回左上角原地擦掉（\x1b[J），再清畫面
const std::string SPLASH_END = std::string(ui::color::BASE) + "\x1b[H\x1b[J" + CLEAR;

// 把開場動畫的輸出切成一格一格：第一格前是清畫面，之後每格以 \x1b[H 開頭，最後是 SPLASH_END
std::vector<std::string> splashFrames(const std::string& out) {
    std::vector<std::string> frames;
    if (!out.starts_with(CLEAR) || !out.ends_with(SPLASH_END)) {
        return frames;
    }
    const std::string body = out.substr(CLEAR.size(), out.size() - CLEAR.size() - SPLASH_END.size());
    std::size_t begin = 0;
    for (std::size_t home = body.find("\x1b[H"); home != std::string::npos; home = body.find("\x1b[H", begin)) {
        frames.push_back(body.substr(begin, home - begin));
        begin = home + 3;
    }
    frames.push_back(body.substr(begin));
    return frames;
}

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        lines.push_back(line);
    }
    return lines;
}

bool hasBlock(const std::string& line) {
    return contains(line, "█") || contains(line, "▀") || contains(line, "▄");
}

}  // namespace

TEST(SplashTest, SixBigCharactersFitIn92ColumnsAnd16Lines) {
    const AnimationsOn on;
    const auto frames = splashFrames(splashOutput());
    ASSERT_EQ(frames.size(), 20u);
    for (const auto& frame : frames) {
        const auto lines = splitLines(frame);
        EXPECT_LE(lines.size(), 16u);
        int logoLines = 0;
        for (const auto& line : lines) {
            EXPECT_LE(ui::displayWidth(line), 92u) << line;
            logoLines += hasBlock(line) ? 1 : 0;
        }
        EXPECT_EQ(logoLines, 9);  // 「台大訂餐系統」每字 18 點高，半格方塊一行畫兩點
        EXPECT_TRUE(contains(frame, "NTU Food Order"));
    }
}

TEST(SplashTest, EachFrameRedrawsInPlaceWithoutScrolling) {
    const AnimationsOn on;
    const std::string out = splashOutput();
    const auto frames = splashFrames(out);
    ASSERT_EQ(frames.size(), 20u);
    // 只有開頭和結尾清畫面，中間每格都用 \x1b[H 回左上角覆蓋
    EXPECT_EQ(out.find("\x1b[2J", CLEAR.size()), out.size() - CLEAR.size() + std::string(ui::color::BASE).size());
    for (const auto& frame : frames) {
        EXPECT_EQ(std::count(frame.begin(), frame.end(), '\n'), 15);  // 16 行只換 15 次行
        EXPECT_FALSE(frame.ends_with("\n"));                       // 最後一行不換行，不會捲動
    }
}

TEST(SplashTest, EveryLinePaintsWhiteBackgroundToRightEdge) {
    const AnimationsOn on;
    const auto frames = splashFrames(splashOutput());
    ASSERT_EQ(frames.size(), 20u);
    for (const auto& frame : frames) {
        for (const auto& line : splitLines(frame)) {
            EXPECT_TRUE(line.starts_with(ui::color::BASE)) << line;
            EXPECT_TRUE(line.ends_with("\x1b[K")) << line;
        }
    }
}

TEST(SplashTest, ClearsWholeScreenAfterSplash) {
    const AnimationsOn on;
    // 先原地擦掉 Logo（不會捲動的 \x1b[J），再清畫面
    EXPECT_TRUE(splashOutput().ends_with(SPLASH_END));
}

TEST(SplashTest, RunAppClearsBetweenLastSplashFrameAndEntryScreen) {
    const AnimationsOn on;
    const std::string out = runAppOutput("0\n");
    const auto lastFrame = out.rfind("NTU Food Order");
    const auto entry = out.find("台大點餐");
    ASSERT_NE(lastFrame, std::string::npos);
    ASSERT_NE(entry, std::string::npos);
    ASSERT_LT(lastFrame, entry);
    const std::string between = out.substr(lastFrame, entry - lastFrame);
    EXPECT_TRUE(contains(between, CLEAR));
    // 開場自己的結尾（原地擦掉 + 清畫面）也在入口畫面之前
    EXPECT_TRUE(contains(between, SPLASH_END));
}

TEST(PageTransitionTest, FirstFrameClearsScreenBeforeFirstLine) {
    const auto on = runThreeLines("0\n", true);
    EXPECT_TRUE(on.output.starts_with(CLEAR + "第一行")) << on.output;
}

TEST(SplashTest, RunAppPlaysSplashThenSameEntryScreen) {
    for (const std::string input : {"0\n", "L\n0\n", "9\n0\n"}) {
        const std::string withoutSplash = runAppOutput(input);
        EXPECT_TRUE(withoutSplash.starts_with(CLEAR)) << input;  // 入口畫面自己也先清畫面
        const AnimationsOn on;
        // 開場動畫之後的輸出，跟沒有動畫時一個位元都不差
        EXPECT_EQ(runAppOutput(input), splashOutput() + withoutSplash) << input;
    }
}

// ── 麵包屑導覽列 ──

namespace {

std::string capture(const std::string& input, const std::function<void(ui::Io&)>& body) {
    std::istringstream in(input);
    std::ostringstream out;
    ui::Io io{in, out};
    body(io);
    ui::setLang(ui::Lang::Zh);
    return out.str();
}

// 畫面最上面的空行加灰色導覽列那一行（drawScreen 每行結尾都有 \x1b[K）
std::string barLine(const std::string& text) { return "\x1b[K\n" + ui::paint(text, ui::color::GRAY) + "\x1b[K\n"; }

ui::Block oneButton(ui::Hotkeys& keys, const std::string& text, ui::Action action) {
    return ui::Block{text, keys.add(std::move(action)) + " 按鈕"};
}

const ui::PageTitle HOME{"首頁", "Home"};

}  // namespace

TEST(BreadcrumbTest, JoinsTitlesInCurrentLanguage) {
    const std::vector<ui::PageTitle> path{HOME, {"菜單", "Menu"}, {"椰林雞腿便當", "椰林雞腿便當"}};
    EXPECT_EQ(ui::breadcrumbText(path, 92), "首頁 › 菜單 › 椰林雞腿便當");
    ui::setLang(ui::Lang::En);
    EXPECT_EQ(ui::breadcrumbText(path, 92), "Home › Menu › 椰林雞腿便當");
    EXPECT_EQ(ui::breadcrumbText({{"只有中文", ""}}, 92), "只有中文");  // 沒有英文就用中文
    ui::setLang(ui::Lang::Zh);
}

TEST(BreadcrumbTest, TooLongIsCutFromLeftWithEllipsis) {
    std::vector<ui::PageTitle> path(20, {"很長的頁面名稱", "A very long page name"});
    path.push_back({"最後一頁", "Last page"});
    for (const auto language : {ui::Lang::Zh, ui::Lang::En}) {
        ui::setLang(language);
        const std::string text = ui::breadcrumbText(path, 92);
        EXPECT_LE(ui::displayWidth(text), 92u) << text;
        EXPECT_GE(ui::displayWidth(text), 90u) << text;  // 盡量放滿，不會砍太多
        EXPECT_TRUE(text.starts_with("…")) << text;
        EXPECT_TRUE(text.ends_with(language == ui::Lang::Zh ? "最後一頁" : "Last page")) << text;
    }
    ui::setLang(ui::Lang::Zh);
}

TEST(BreadcrumbTest, ScreenWithoutTitleStaysTheSame) {
    const std::string out =
        capture("0\n", [](ui::Io& io) { ui::runScreen(io, [](ui::Hotkeys&) { return ui::Block{"第一行"}; }); });
    EXPECT_TRUE(out.starts_with(CLEAR + "第一行")) << out;  // 第一行就是畫面本身，沒有多一行導覽列
    EXPECT_FALSE(contains(out, "›"));
    EXPECT_TRUE(ui::pagePath().empty());
}

TEST(BreadcrumbTest, TitledScreenShowsGrayBarOnTopAndPopsOnExit) {
    const std::string out = capture(
        "0\n", [](ui::Io& io) { ui::runScreen(io, [](ui::Hotkeys&) { return ui::Block{"第一行"}; }, HOME); });
    EXPECT_TRUE(out.starts_with(CLEAR + barLine("首頁") + "第一行")) << out;
    EXPECT_TRUE(ui::pagePath().empty());
}

TEST(BreadcrumbTest, OpenFeatureAddsNameAndItemThenShrinksAfterBack) {
    std::size_t depthInside = 0;
    ui::registerFeature(ui::Feature::Favorites, [&depthInside](ui::Io& io) {
        depthInside = ui::pagePath().size();
        ui::runScreen(io, [](ui::Hotkeys&) { return ui::Block{"收藏內容"}; });  // 組員的畫面：沒傳標題
    });
    const std::string out = capture("1\n0\n0\n", [](ui::Io& io) {
        ui::runScreen(io, [](ui::Hotkeys& keys) {
            return oneButton(keys, "首頁內容", ui::opener(ui::Feature::Favorites, "椰林雞腿便當"));
        }, HOME);
    });
    EXPECT_EQ(depthInside, 3u);  // 首頁、收藏店家、椰林雞腿便當
    // 功能裡第一個畫面用 openFeature 自動加的標題顯示導覽列
    const auto deep = out.find(barLine("首頁 › 收藏店家 › 椰林雞腿便當") + "收藏內容");
    ASSERT_NE(deep, std::string::npos) << out;
    // 按 0 回到首頁後，導覽列變回「首頁」
    EXPECT_NE(out.find(barLine("首頁") + "首頁內容", deep), std::string::npos);
    EXPECT_TRUE(ui::pagePath().empty());
}

TEST(BreadcrumbTest, UntitledSubScreenInsideFeatureHasNoBar) {
    ui::registerFeature(ui::Feature::Favorites, [](ui::Io& io) {
        ui::runScreen(io, [](ui::Hotkeys& keys) {
            return oneButton(keys, "第一層", [](ui::Io& inner) {
                ui::runScreen(inner, [](ui::Hotkeys&) { return ui::Block{"第二層"}; });
            });
        });
    });
    const std::string out = capture("1\n1\n0\n0\n0\n", [](ui::Io& io) {
        ui::runScreen(io, [](ui::Hotkeys& keys) { return oneButton(keys, "首頁內容", ui::opener(ui::Feature::Favorites)); },
                      HOME);
    });
    EXPECT_TRUE(contains(out, barLine("首頁 › 收藏店家") + "第一層"));
    EXPECT_TRUE(contains(out, CLEAR + "第二層"));  // 沒傳標題的第二層維持原樣
    EXPECT_TRUE(ui::pagePath().empty());
}

TEST(BreadcrumbTest, SubScreenWithOwnTitleExtendsPath) {
    ui::registerFeature(ui::Feature::Favorites, [](ui::Io& io) {
        ui::runScreen(io, [](ui::Hotkeys& keys) {
            return oneButton(keys, "第一層", [](ui::Io& inner) {
                ui::runScreen(inner, [](ui::Hotkeys&) { return ui::Block{"明細內容"}; }, {"明細", "Details"});
            });
        });
    });
    const std::string out = capture("1\n1\nL\n0\n0\n0\n", [](ui::Io& io) {
        ui::runScreen(io, [](ui::Hotkeys& keys) { return oneButton(keys, "首頁內容", ui::opener(ui::Feature::Favorites, "椰林雞腿便當")); },
                      HOME);
    });
    EXPECT_TRUE(contains(out, barLine("首頁 › 收藏店家 › 椰林雞腿便當 › 明細") + "明細內容"));
    // 按 L 換英文後，導覽列也跟著換
    EXPECT_TRUE(contains(out, barLine("Home › Favorites › 椰林雞腿便當 › Details") + "明細內容"));
    EXPECT_TRUE(ui::pagePath().empty());
}

TEST(BreadcrumbTest, CustomLoopFeatureStaysTheSameAndCleansUpPath) {
    // 組員自己寫迴圈（沒用 runScreen）的畫面：不會多出導覽列，離開後路徑也清乾淨
    ui::registerFeature(ui::Feature::Favorites, [](ui::Io& io) {
        ui::clearScreen(io.out);
        io.out << "自己畫的畫面\n";
        ui::waitEnter(io);
    });
    const std::string out = capture("\n", [](ui::Io& io) { ui::openFeature(io, ui::Feature::Favorites, "雞腿"); });
    EXPECT_TRUE(out.starts_with(CLEAR + "自己畫的畫面")) << out;
    EXPECT_FALSE(contains(out, "›"));
    EXPECT_TRUE(ui::pagePath().empty());
}

TEST(BreadcrumbTest, FrontendAndBackendStayWithin92WithBar) {
    for (const auto language : {ui::Lang::Zh, ui::Lang::En}) {
        for (const auto render : {ui::renderFrontend, ui::renderBackend}) {
            // 很深的路徑也一樣：導覽列太長會從左邊省略
            for (int i = 0; i < 15; ++i) {
                ui::pushPageTitle({"很長的頁面名稱", "A very long page name"});
            }
            const std::string out = capture(language == ui::Lang::Zh ? "0\n" : "L\n0\n",
                                            [render](ui::Io& io) { ui::runScreen(io, render, HOME); });
            for (int i = 0; i < 15; ++i) {
                ui::popPageTitle();
            }
            // 清畫面會回到左上角：測試裡沒有真的按 Enter，提示文字和下一個畫面會黏在同一行，先在清畫面處斷行
            std::string screens = out;
            for (auto pos = screens.find(CLEAR); pos != std::string::npos; pos = screens.find(CLEAR, pos + 1)) {
                screens.replace(pos, CLEAR.size(), "\n");
            }
            for (const auto& line : splitLines(screens)) {
                EXPECT_LE(ui::displayWidth(line), 92u) << line;
            }
            EXPECT_TRUE(contains(out, ui::color::GRAY + std::string("…")));
        }
    }
    EXPECT_TRUE(ui::pagePath().empty());
}

TEST(BreadcrumbTest, AnimationsKeepBarInEveryFrame) {
    const AnimationsOn on;
    const std::string out = capture("1\n0\n", [](ui::Io& io) {
        ui::runScreen(io, [](ui::Hotkeys& keys) { return oneButton(keys, "首頁內容", [](ui::Io&) {}); }, HOME);
    });
    // 第一次畫（轉場）、按下回饋、按完重畫，三次都有導覽列，位置不變
    std::size_t count = 0;
    for (auto pos = out.find(CLEAR + barLine("首頁")); pos != std::string::npos;
         pos = out.find(CLEAR + barLine("首頁"), pos + 1)) {
        ++count;
    }
    EXPECT_EQ(count, 3u);
    // 轉場每行等 8 毫秒：空行和導覽列也算（空行 + 導覽列 + 2 行內容 + 空白 + 說明列 = 6 行）
    EXPECT_EQ(std::count(waits.begin(), waits.end(), std::chrono::milliseconds{8}), 6);
}

TEST(BreadcrumbTest, EntryScreenHasNoBarSoPathStartsAtHome) {
    // 入口沒有標題：入口畫面沒有導覽列，前台、後台的路徑從「首頁」「後台首頁」開始
    const std::string out = runAppOutput("L\n0\n");
    EXPECT_FALSE(contains(out, ui::color::GRAY + std::string("入口")));
    EXPECT_FALSE(contains(out, ui::color::GRAY + std::string("Start")));
    EXPECT_FALSE(contains(out, "›"));
    EXPECT_TRUE(ui::pagePath().empty());
}

TEST(BreadcrumbTest, BlankLineAboveBar) {
    const std::string out = capture(
        "0\n", [](ui::Io& io) { ui::runScreen(io, [](ui::Hotkeys&) { return ui::Block{"第一行"}; }, HOME); });
    // 清畫面後先是空行（只有 \x1b[K 塗白底），再來才是導覽列和畫面
    EXPECT_TRUE(out.starts_with(CLEAR + "\x1b[K\n" + ui::paint("首頁", ui::color::GRAY) + "\x1b[K\n第一行")) << out;
}

// ── 清畫面 ──

TEST(ClearScreenTest, ClearsScreenAndScrollbackThenHomesCursor) {
    std::ostringstream out;
    ui::clearScreen(out);
    // \x1b[2J 清畫面、\x1b[3J 清捲動紀錄、\x1b[H 游標回左上角（AGENTS.md 規定的寫法）
    EXPECT_EQ(out.str(), std::string(ui::color::BASE) + "\x1b[2J\x1b[3J\x1b[H");
}

TEST(ClearScreenTest, RestoreTerminalAlsoClearsScrollback) {
    std::ostringstream out;
    ui::restoreTerminal(out);
    EXPECT_EQ(out.str(), "\x1b[0m\x1b[2J\x1b[3J\x1b[H");
}

// ── 外送倒數 ──

namespace {

const auto ETA_T0 = std::chrono::system_clock::time_point{} + std::chrono::hours{1000};

// 假的現在時間、假的 provider、前台顯示開關：測試期間設定，離開時全部恢復
struct FakeDelivery {
    std::chrono::system_clock::time_point now = ETA_T0;
    std::optional<ui::DeliveryStatus> status;
    explicit FakeDelivery(bool visible = true) {
        ui::setLang(ui::Lang::Zh);
        ui::setClock([this] { return now; });
        ui::setDeliveryProvider([this] { return status; });
        ui::setDeliveryCountdownVisible(visible);
    }
    ~FakeDelivery() {
        ui::setDeliveryCountdownVisible(false);
        ui::setDeliveryProvider({});
        ui::setClock({});
        ui::setLang(ui::Lang::Zh);
    }
    FakeDelivery(const FakeDelivery&) = delete;
    FakeDelivery& operator=(const FakeDelivery&) = delete;
};

// 有標題的一頁（有導覽列）跑完 input，回傳輸出
std::string runTitledPage(const std::string& input, const ui::PageTitle& title = {"訂單", "Orders"},
                          const ui::Action& action = [](ui::Io&) {}) {
    std::istringstream in(input);
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runScreen(io, [&](ui::Hotkeys& keys) { return ui::Block{keys.add(action) + " 按鈕"}; }, title);
    return out.str();
}

std::string runUntitledPage(const std::string& input) {
    std::istringstream in(input);
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runScreen(io, [](ui::Hotkeys& keys) { return ui::Block{keys.add([](ui::Io&) {}) + " 按鈕"}; });
    return out.str();
}

std::size_t countOf(const std::string& text, const std::string& part) {
    std::size_t n = 0;
    for (auto pos = text.find(part); pos != std::string::npos; pos = text.find(part, pos + part.size())) {
        ++n;
    }
    return n;
}

}  // namespace

TEST(DeliveryCountdownTest, NoProviderOrNoOrderKeepsOutputIdentical) {
    ui::setLang(ui::Lang::Zh);
    // 說明列的「最後更新 HH:MM:SS」跟著時間變（FakeDelivery 會換時間），比較前拿掉
    const auto withoutTime = [](const std::string& text) {
        return std::regex_replace(text, std::regex("最後更新 [0-9]{2}:[0-9]{2}:[0-9]{2}"), "最後更新");
    };
    const std::string titled = withoutTime(runTitledPage("\n0\n"));
    const std::string untitled = withoutTime(runUntitledPage("0\n"));
    {
        FakeDelivery fake;  // 有 provider，但沒有進行中的訂單
        EXPECT_EQ(withoutTime(runTitledPage("\n0\n")), titled);
        EXPECT_EQ(withoutTime(runUntitledPage("0\n")), untitled);
    }
    {
        FakeDelivery hidden(false);  // 有訂單，但不在前台（後台、入口）
        hidden.status = ui::DeliveryStatus{1, ETA_T0 + std::chrono::minutes{5}};
        EXPECT_EQ(withoutTime(runTitledPage("\n0\n")), titled);
        EXPECT_EQ(withoutTime(runUntitledPage("0\n")), untitled);
    }
}

// 首頁：先重新讀檔再算倒數。店家剛接的單在顧客輸入「~」回首頁的那一次重畫就看得到，不用再按一次 Enter
TEST(DeliveryCountdownTest, HomeReadsDataBeforeCountdown) {
    FakeDelivery fake;
    static FakeDelivery* target = nullptr;  // static：refresher 會一直留在清單裡，測試結束後不能再碰 fake
    static bool accepted = false;
    accepted = false;
    target = &fake;
    ui::addDataRefresher([] {
        if (target != nullptr && accepted) {
            target->status = ui::DeliveryStatus{1, ETA_T0 + std::chrono::minutes{5}};
        }
    });
    ui::setAnimationsEnabled(false);
    std::vector<ui::DeliveryPhase> shown;
    std::istringstream in("1\n~\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runHome(io, [&](ui::Hotkeys& keys) {
        shown.push_back(ui::currentDelivery().phase);
        return ui::Block{keys.add([](ui::Io& inner) {
            accepted = true;  // 顧客在別的畫面時，店家在另一個視窗接單
            ui::runScreen(inner, [](ui::Hotkeys&) { return ui::Block{"別的畫面"}; });
        }) + " 功能"};
    }, {"首頁", "Home"});
    target = nullptr;
    ui::setAnimationsEnabled(true);
    ASSERT_EQ(shown.size(), 2U);
    EXPECT_EQ(shown[0], ui::DeliveryPhase::None);
    EXPECT_EQ(shown[1], ui::DeliveryPhase::OnTheWay);
    EXPECT_TRUE(contains(out.str(), "外送中・約 5 分鐘送達"));
}

TEST(DeliveryCountdownTest, RoundsUpAndUpdatesOnEveryRedraw) {
    FakeDelivery fake;
    fake.status = ui::DeliveryStatus{1, ETA_T0 + std::chrono::minutes{12} + std::chrono::seconds{30}};
    // 按下按鈕時把假時間往後調 5 分鐘，下一次重畫就要顯示新的剩餘時間
    const std::string out =
        runTitledPage("1\n0\n", {"訂單", "Orders"}, [&](ui::Io&) { fake.now += std::chrono::minutes{5}; });
    EXPECT_TRUE(contains(out, "🛵 外送中・約 13 分鐘送達"));  // 12 分 30 秒無條件進位
    EXPECT_TRUE(contains(out, "🛵 外送中・約 8 分鐘送達"));
    fake.now = ETA_T0 + std::chrono::minutes{12} + std::chrono::seconds{10};  // 剩 20 秒也算 1 分鐘
    EXPECT_TRUE(contains(runTitledPage("0\n"), "約 1 分鐘送達"));
}

TEST(DeliveryCountdownTest, DeliveredShowsOnceThenDisappears) {
    FakeDelivery fake;
    fake.status = ui::DeliveryStatus{1, ETA_T0};
    fake.now = ETA_T0 + std::chrono::minutes{3};
    const std::string out = runTitledPage("\n\n0\n");  // 畫 3 次：只有第 1 次有「已送達」
    EXPECT_EQ(countOf(out, "🛵 已送達"), 1u);
    EXPECT_EQ(countOf(out, "訂單"), 3u);  // 導覽列還在，只是右邊的「已送達」不見了
    EXPECT_FALSE(contains(runTitledPage("0\n"), "已送達"));                // 同一筆訂單換頁也不再顯示

    fake.status = ui::DeliveryStatus{2, ETA_T0};  // 新的訂單送達：再顯示一次
    EXPECT_EQ(countOf(runTitledPage("\n0\n"), "🛵 已送達"), 1u);
}

TEST(DeliveryCountdownTest, PressRedrawKeepsDeliveredVisible) {
    FakeDelivery fake;
    fake.status = ui::DeliveryStatus{3, ETA_T0};
    const AnimationsOn on;
    // 按 1：正常畫 + 按下回饋重畫都要有「已送達」，不會在按下時閃掉；之後的重畫沒有
    const std::string out = runTitledPage("1\n0\n");
    EXPECT_EQ(countOf(out, "🛵 已送達"), 2u);
}

TEST(DeliveryCountdownTest, LongPathIsTruncatedButCountdownKeptWithin92Columns) {
    for (const auto lang : {ui::Lang::Zh, ui::Lang::En}) {
        FakeDelivery fake;
        ui::setLang(lang);
        fake.status = ui::DeliveryStatus{1, ETA_T0 + std::chrono::minutes{12}};
        ui::pushPageTitle({"首頁", "Home"});
        ui::pushPageTitle({"搜尋", "Search"});
        const std::string out =
            runTitledPage("0\n", {"非常非常長的店名非常非常長的店名｜非常非常長的餐點名稱非常非常長的餐點名稱",
                                  "A very very long store name | a very very long dish name for testing"});
        ui::popPageTitle();
        ui::popPageTitle();
        const std::string countdown = lang == ui::Lang::Zh ? "🛵 外送中・約 12 分鐘送達" : "🛵 On the way · ~12 min";
        const auto start = out.find("…");
        ASSERT_NE(start, std::string::npos);  // 路徑有截斷
        const auto lineStart = out.rfind('\n', start) + 1;
        const std::string bar = out.substr(lineStart, out.find('\n', start) - lineStart);
        EXPECT_TRUE(contains(bar, countdown));  // 倒數完整
        EXPECT_LE(ui::displayWidth(bar), 92u) << bar;
        EXPECT_GE(ui::displayWidth(bar), 90u);  // 倒數靠右（最多差 1 格：寬字截斷時）
    }
}

TEST(DeliveryCountdownTest, UntitledScreenGetsCountdownLine) {
    FakeDelivery fake;
    fake.status = ui::DeliveryStatus{1, ETA_T0 + std::chrono::minutes{3}};
    const std::string out = runUntitledPage("0\n");
    EXPECT_TRUE(contains(out, "約 3 分鐘送達"));
    // 沒有導覽列：那一行左邊是空白，倒數靠右
    const auto pos = out.find("🛵");
    const auto lineStart = out.rfind('\n', pos) + 1;
    const std::string line = out.substr(lineStart, out.find('\n', pos) - lineStart);
    EXPECT_EQ(ui::displayWidth(line), 92u);
}

TEST(DeliveryCountdownTest, FrontendOnlyAndBottomBarUsesSameData) {
    FakeDelivery fake(false);
    fake.status = ui::DeliveryStatus{1, ETA_T0 + std::chrono::minutes{12} + std::chrono::seconds{30}};
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runFrontend(io);
    // 導覽列和首頁底列用字一樣、分鐘數一樣，底列跟著 provider，不是示範的 12 分鐘
    EXPECT_EQ(countOf(out.str(), "外送中・約 13 分鐘送達"), 2u);
    EXPECT_FALSE(contains(out.str(), "約 12 分鐘送達"));
    // 離開前台後關掉：入口、後台這類畫面不顯示
    EXPECT_FALSE(contains(runTitledPage("0\n"), "🛵"));
}

TEST(DeliveryCountdownTest, BottomBarWithoutOrderOrDelivered) {
    FakeDelivery fake(false);
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runFrontend(io);  // 有 provider 但沒有訂單：底列不再顯示示範的 12 分鐘
    EXPECT_TRUE(contains(out.str(), "外送地圖"));
    EXPECT_TRUE(contains(out.str(), "目前沒有外送中的訂單"));
    EXPECT_FALSE(contains(out.str(), "🛵 外送中"));

    fake.status = ui::DeliveryStatus{1, ETA_T0};
    std::istringstream in2("0\n");
    std::ostringstream out2;
    ui::Io io2{in2, out2};
    ui::runFrontend(io2);
    EXPECT_EQ(countOf(out2.str(), "已送達"), 2u);  // 導覽列和底列各一次，同一次重畫
}

TEST(DeliveryCountdownTest, BottomBarWordingMatchesBreadcrumb) {
    // 沒註冊 provider：底列顯示示範的 12 分鐘，用字跟導覽列一樣
    ui::setDeliveryProvider({});
    for (const auto lang : {ui::Lang::Zh, ui::Lang::En}) {
        ui::setLang(lang);
        ui::Hotkeys keys;
        std::string text;
        for (const auto& line : ui::renderFrontend(keys)) {
            text += line + "\n";
        }
        EXPECT_TRUE(contains(text, lang == ui::Lang::Zh ? "外送中・約 12 分鐘送達" : "On the way · ~12 min"));
        EXPECT_FALSE(contains(text, "抵達"));
    }
    ui::setLang(ui::Lang::Zh);
}

// ── 全螢幕：偵測視窗大小 ──

TEST(ScreenSizeTest, ParsesCursorReport) {
    using S = ui::ScreenSize;
    EXPECT_EQ(ui::parseCursorReport("\x1b[40;120R"), (S{120, 40}));
    EXPECT_EQ(ui::parseCursorReport("\x1b[1;1R"), (S{1, 1}));
    EXPECT_EQ(ui::parseCursorReport("\x1b[9999;9999R"), (S{9999, 9999}));
    // 前後夾雜使用者打的字
    EXPECT_EQ(ui::parseCursorReport("abc\x1b[50;150Rxyz"), (S{150, 50}));
    EXPECT_EQ(ui::parseCursorReport("1 \x1b[50;150R"), (S{150, 50}));
    // 好幾個回報取最後一個
    EXPECT_EQ(ui::parseCursorReport("\x1b[40;100R\x1b[60;200R"), (S{200, 60}));
    // 前面有壞掉的回報，後面的還是讀得到
    EXPECT_EQ(ui::parseCursorReport("\x1b[40;\x1b[45;130R"), (S{130, 45}));
    EXPECT_EQ(ui::parseCursorReport("\x1b\x1b[45;130R"), (S{130, 45}));
    // DECXCPR（\x1b[?6n）的回報：多一個「?」，後面可能有頁碼
    EXPECT_EQ(ui::parseCursorReport("\x1b[?40;100;1R"), (S{100, 40}));
    EXPECT_EQ(ui::parseCursorReport("\x1b[?50;200R"), (S{200, 50}));
    EXPECT_EQ(ui::parseCursorReport("\x1b[50;200R\x1b[?50;200;1R"), (S{200, 50}));
}

TEST(ScreenSizeTest, RejectsBadCursorReport) {
    for (const std::string bad : {
             "",
             "\n",
             "1",
             "abc",
             "\x1b",
             "\x1b[",
             "\x1b[40",
             "\x1b[40;",
             "\x1b[40;120",            // 缺 R
             "\x1b[40120R",            // 缺 ;
             "\x1b[;120R",             // 缺列
             "\x1b[40;R",              // 缺欄
             "\x1b[0;120R",            // 0 不合法
             "\x1b[40;0R",
             "\x1b[40;12aR",           // 非數字
             "\x1b[-40;120R",
             "\x1b[ 40;120R",
             "\x1b[40;120;5R",         // 多一個數字
             "\x1b[12345;120R",        // 超過 4 位數
             "\x1b[40;99999999999999999999R",
             "[40;120R",               // 沒有 ESC
             "^[[40;120R",             // 終端機回顯的文字，不是真的 ESC
             "\x1b]40;120R",
             "\x1b[40;120r",
             "\x1b[?40R",              // ? 形式缺欄
             "\x1b[?40;120;R",         // 頁碼是空的
             "\x1b[?40;120;1;2R",      // 多兩個數字
             "\x1b[??40;120R",
         }) {
        EXPECT_EQ(ui::parseCursorReport(bad), std::nullopt);
    }
}

TEST(ScreenSizeTest, StripsCursorReports) {
    EXPECT_EQ(ui::stripCursorReports("\x1b[40;120R"), "");
    EXPECT_EQ(ui::stripCursorReports("1\x1b[40;120R"), "1");
    EXPECT_EQ(ui::stripCursorReports("\x1b[40;120R2"), "2");
    EXPECT_EQ(ui::stripCursorReports("a\x1b[1;2Rb\x1b[3;4Rc"), "abc");
    EXPECT_EQ(ui::stripCursorReports("\x1b[40;R 3"), "\x1b[40;R 3");  // 不是回報就不動
    EXPECT_EQ(ui::stripCursorReports("便當"), "便當");
    EXPECT_EQ(ui::stripCursorReports("1\x1b[?40;120;1R"), "1");
}

TEST(ScreenSizeTest, ChoosesSizeWithinLimits) {
    using S = ui::ScreenSize;
    const S fallback{100, 40};
    EXPECT_EQ(ui::chooseScreenSize(std::nullopt), fallback);
    EXPECT_EQ(ui::chooseScreenSize(S{100, 40}), (S{100, 40}));
    EXPECT_EQ(ui::chooseScreenSize(S{99, 40}), fallback);
    EXPECT_EQ(ui::chooseScreenSize(S{100, 39}), fallback);
    EXPECT_EQ(ui::chooseScreenSize(S{80, 24}), fallback);
    EXPECT_EQ(ui::chooseScreenSize(S{1, 1}), fallback);
    EXPECT_EQ(ui::chooseScreenSize(S{150, 50}), (S{150, 50}));
    EXPECT_EQ(ui::chooseScreenSize(S{250, 80}), (S{250, 80}));
    EXPECT_EQ(ui::chooseScreenSize(S{251, 80}), (S{250, 80}));
    EXPECT_EQ(ui::chooseScreenSize(S{250, 81}), (S{250, 80}));
    EXPECT_EQ(ui::chooseScreenSize(S{9999, 9999}), (S{250, 80}));
    EXPECT_EQ(ui::chooseScreenSize(S{300, 50}), (S{250, 50}));
    EXPECT_EQ(ui::chooseScreenSize(S{120, 200}), (S{120, 80}));
    EXPECT_EQ(ui::chooseScreenSize(S{300, 30}), fallback);  // 有一邊太小就是太小
}

namespace {

// 偵測一次：回傳偵測後的大小、輸出、下一次 readLine 讀到的內容
struct Detected {
    bool ok;
    ui::ScreenSize size;
    std::string out;
    std::optional<std::string> next;
};
Detected detect(const std::string& input) {
    ui::setScreenSize({123, 45});  // 先設成別的值，確認偵測真的有改
    std::istringstream in(input);
    std::ostringstream out;
    ui::Io io{in, out};
    const bool ok = ui::detectScreenSize(io, "按 Enter 開始");
    const ui::ScreenSize size = ui::screenSize();
    const auto next = ui::readLine(io, "");
    ui::setScreenSize(ui::DEFAULT_SCREEN);
    return {ok, size, out.str(), next};
}

}  // namespace

TEST(ScreenSizeTest, DetectsSizeWhenOnlyExtendedReportArrives) {
    // Windows Terminal 開場那一次：\x1b[6n 的回報被當成功能鍵吃掉，只剩 \x1b[?6n 的回報
    const Detected d = detect("\x1b[?50;150;1R\n0\n");
    EXPECT_TRUE(d.ok);
    EXPECT_EQ(d.size, (ui::ScreenSize{150, 50}));
    EXPECT_EQ(d.next, "0");
    EXPECT_NE(d.out.find("\x1b[6n\x1b[?6n"), std::string::npos);
}

TEST(ScreenSizeTest, DetectsSizeFromTerminalReport) {
    const Detected d = detect("\x1b[50;150R\n0\n");
    EXPECT_TRUE(d.ok);
    EXPECT_EQ(d.size, (ui::ScreenSize{150, 50}));
    EXPECT_EQ(d.next, "0");
    // 有送出移到右下角＋要求回報，而且之後清畫面（含捲動紀錄），回顯的回報不會留在畫面上
    const auto request = d.out.find("\x1b[999;999H\x1b[6n");
    ASSERT_NE(request, std::string::npos);
    EXPECT_NE(d.out.find("\x1b[2J\x1b[3J\x1b[H", request), std::string::npos);
    EXPECT_TRUE(contains(d.out, "按 Enter 開始"));
}

TEST(ScreenSizeTest, ReportTypedBeforeOrAfterEnterKeepsUserText) {
    // 使用者在回報之前或之後打的字留給下一個畫面
    EXPECT_EQ(detect("1\x1b[50;150R\n0\n").next, "1");
    EXPECT_EQ(detect("\x1b[50;150R2\n0\n").next, "2");
    EXPECT_EQ(detect("1\x1b[50;150R\n0\n").size, (ui::ScreenSize{150, 50}));
}

TEST(ScreenSizeTest, FallsBackWhenTerminalDoesNotAnswer) {
    // 只按 Enter：終端機不支援回報
    Detected d = detect("\n0\n");
    EXPECT_EQ(d.size, ui::DEFAULT_SCREEN);
    EXPECT_EQ(d.next, "0");
    // 輸入重導向：第一行「1」不是回報，用 100×40，「1」交給下一個畫面，不會被吃掉
    d = detect("1\n0\n");
    EXPECT_EQ(d.size, ui::DEFAULT_SCREEN);
    EXPECT_EQ(d.next, "1");
    // 回顯的文字不是回報
    EXPECT_EQ(detect("^[[50;150R\n").size, ui::DEFAULT_SCREEN);
    // 太大：縮到 250×80
    EXPECT_EQ(detect("\x1b[100;300R\n").size, (ui::ScreenSize{250, 80}));
}

TEST(ScreenSizeTest, EndOfInputStopsDetection) {
    const Detected d = detect("");
    EXPECT_FALSE(d.ok);
    EXPECT_EQ(d.next, std::nullopt);
}

TEST(ScreenSizeTest, TooSmallWindowAsksToEnlarge) {
    // 偵測到 80×24：版面用 100×40，提示放大，按 Enter 繼續（這一行不會變成下一個畫面的輸入）
    Detected d = detect("\x1b[24;80R\n\n0\n");
    EXPECT_EQ(d.size, ui::DEFAULT_SCREEN);
    EXPECT_TRUE(contains(d.out, "視窗太小（偵測到 80×24）"));
    EXPECT_TRUE(contains(d.out, "重新偵測畫面大小"));
    EXPECT_EQ(d.next, "0");
    // 同一行已經有使用者打的字：直接交給下一個畫面，不再多等一次 Enter
    d = detect("\x1b[24;80R1\n0\n");
    EXPECT_EQ(d.next, "1");
}

TEST(ScreenSizeTest, LateReportIsRemovedFromNextInput) {
    // 回報在使用者按 Enter 之後才到，混進下一行：readLine 會去掉，不會變成輸入錯誤
    std::istringstream in("\x1b[50;150R3\n\x1b[50;150R\n");
    std::ostringstream out;
    ui::Io io{in, out};
    EXPECT_EQ(ui::readLine(io, ""), "3");
    EXPECT_EQ(ui::readLine(io, ""), "");
}

TEST(ScreenSizeTest, WidthAndHeightFollowSwitch) {
    ui::setScreenSize({150, 50});
    EXPECT_EQ(ui::screenWidth(), 92u);  // 測試程式預設關閉全螢幕
    EXPECT_EQ(ui::screenHeight(), 0u);
    ui::setFullScreenEnabled(true);
    EXPECT_EQ(ui::screenWidth(), 149u);  // 少 1 欄，最後一欄不寫字
    EXPECT_EQ(ui::screenHeight(), 50u);
    ui::setFullScreenEnabled(false);
    ui::setScreenSize(ui::DEFAULT_SCREEN);
}

// ── 全螢幕：版面 ──

namespace {

// 測試全螢幕時打開總開關並設定視窗大小；離開時恢復成關閉（其他測試的輸出跟以前一樣）
struct FullScreenOn {
    explicit FullScreenOn(ui::ScreenSize size) {
        ui::setFullScreenEnabled(true);
        ui::setScreenSize(size);
    }
    ~FullScreenOn() {
        ui::setFullScreenEnabled(false);
        ui::setScreenSize(ui::DEFAULT_SCREEN);
    }
    FullScreenOn(const FullScreenOn&) = delete;
    FullScreenOn& operator=(const FullScreenOn&) = delete;
};

// 全螢幕的一次畫面：rows[i] 是用游標定位印在第 i+1 列的文字；cursorRow、cursorCol 是最後游標停的位置
struct Frame {
    std::vector<std::string> rows;
    std::size_t cursorRow = 0;
    std::size_t cursorCol = 0;
};

// 從 text[pos] 讀「ESC [ 列 ; 欄 H」，讀到就回傳 true 並把 pos 移到後面
bool readPosition(const std::string& text, std::size_t& pos, std::size_t& row, std::size_t& col) {
    std::size_t i = pos;
    if (text.compare(i, 2, "\x1b[") != 0) {
        return false;
    }
    i += 2;
    std::size_t numbers[2] = {0, 0};
    for (int part = 0; part < 2; ++part) {
        const std::size_t start = i;
        while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
            numbers[part] = numbers[part] * 10 + static_cast<std::size_t>(text[i] - '0');
            ++i;
        }
        if (i == start || i >= text.size() || text[i] != (part == 0 ? ';' : 'H')) {
            return false;
        }
        ++i;
    }
    pos = i;
    row = numbers[0];
    col = numbers[1];
    return true;
}

// 把輸出切成一次一次的畫面（每次清畫面開始一個新畫面），只留有定位到列的畫面
std::vector<Frame> framesOf(const std::string& out) {
    const std::string clear = "\x1b[2J\x1b[3J\x1b[H";
    std::vector<Frame> frames;
    for (auto start = out.find(clear); start != std::string::npos;) {
        const auto next = out.find(clear, start + clear.size());
        const std::string chunk = out.substr(start + clear.size(), next == std::string::npos ? std::string::npos
                                                                                             : next - start - clear.size());
        Frame frame;
        std::size_t pos = 0;
        std::string* current = nullptr;
        while (pos < chunk.size()) {
            std::size_t row = 0;
            std::size_t col = 0;
            if (chunk[pos] == '\x1b' && readPosition(chunk, pos, row, col)) {
                if (col == 1 && row == frame.rows.size() + 1) {
                    frame.rows.emplace_back();
                    current = &frame.rows.back();
                } else {
                    current = nullptr;
                    frame.cursorRow = row;
                    frame.cursorCol = col;
                }
                continue;
            }
            if (current != nullptr) {
                *current += chunk[pos];
            }
            ++pos;
        }
        if (!frame.rows.empty()) {
            frames.push_back(frame);
        }
        start = next;
    }
    return frames;
}

// 每個畫面都剛好 size.rows 列、每列剛好 size.cols − 1 格並以 \x1b[K 結尾（最後一欄只塗白、不寫字），
// 游標停在最後一列
void expectExactFrames(const std::string& out, ui::ScreenSize size, const std::string& where) {
    const auto frames = framesOf(out);
    ASSERT_FALSE(frames.empty()) << where;
    for (std::size_t f = 0; f < frames.size(); ++f) {
        ASSERT_EQ(frames[f].rows.size(), size.rows) << where << " frame " << f;
        for (std::size_t r = 0; r < frames[f].rows.size(); ++r) {
            EXPECT_EQ(ui::displayWidth(frames[f].rows[r]), size.cols - 1) << where << " frame " << f << " row " << r + 1;
            EXPECT_TRUE(frames[f].rows[r].ends_with("\x1b[K")) << where << " frame " << f << " row " << r + 1;
            EXPECT_EQ(frames[f].rows[r].find('\n'), std::string::npos) << where << " frame " << f << " row " << r + 1;
        }
        EXPECT_EQ(frames[f].cursorRow, size.rows) << where << " frame " << f;
    }
}

// 去掉顏色碼和行尾空白，比對文字用
std::string plain(const std::string& text) {
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\x1b') {
            while (i < text.size() && !std::isalpha(static_cast<unsigned char>(text[i]))) {
                ++i;
            }
            continue;
        }
        result += text[i];
    }
    return result.substr(0, result.find_last_not_of(' ') + 1);
}

const std::vector<ui::ScreenSize> SIZES = {{100, 40}, {120, 50}, {133, 41}, {160, 60}, {250, 80}};

// 一個有 lines 行的畫面，每行一個按鈕；按下的號碼記在 pressed
std::string runLongPage(const std::string& input, std::size_t lines, std::vector<int>* pressed = nullptr) {
    std::istringstream in(input);
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runScreen(
        io,
        [&](ui::Hotkeys& keys) {
            ui::Block block;
            for (std::size_t i = 1; i <= lines; ++i) {
                const int number = keys.nextNumber();
                block.push_back(keys.add([pressed, number](ui::Io&) {
                    if (pressed != nullptr) {
                        pressed->push_back(number);
                    }
                }) + " 第 " + std::to_string(i) + " 行");
            }
            return block;
        },
        {"長頁面", "Long"});
    return out.str();
}

}  // namespace

TEST(FullScreenTest, FitColoredKeepsColorsAndCountsWidth) {
    const std::string text = ui::paint("便當", ui::color::RED) + "abc🍱def";
    EXPECT_EQ(ui::fitColored(text, 20), text);  // 放得下就原樣
    const std::string cut = ui::fitColored(text, 6);
    EXPECT_EQ(ui::displayWidth(cut), 6u);
    EXPECT_EQ(plain(cut), "便當a…");
    EXPECT_TRUE(contains(cut, ui::color::RED));
    EXPECT_TRUE(cut.ends_with(std::string("…") + ui::color::BASE));
    // emoji 放不下的那一格：寬度不會超過
    EXPECT_LE(ui::displayWidth(ui::fitColored(text, 8)), 8u);
    EXPECT_EQ(plain(ui::fitColored(text, 8)), "便當abc…");
}

TEST(FullScreenTest, EveryRowFillsWindowOnShortPage) {
    for (const auto size : SIZES) {
        const FullScreenOn on(size);
        const std::string out = runTitledPage("\n9\n1\n0\n");  // 空行、錯誤號碼、按下、返回
        expectExactFrames(out, size, std::to_string(size.cols) + "x" + std::to_string(size.rows));
        const auto frames = framesOf(out);
        const Frame& f = frames.front();
        // 導覽列在最上面；倒數第 2 列是說明、最後一列是提示，游標停在提示後面
        EXPECT_EQ(plain(f.rows[1]), "訂單");
        EXPECT_EQ(plain(f.rows[size.rows - 2]).rfind("0 返回／離開   Enter 重新整理   L English   橘色數字就是按鈕   最後更新 ", 0), 0U);
        EXPECT_EQ(plain(f.rows[size.rows - 1]), "輸入號碼後按 Enter >");
        EXPECT_EQ(f.cursorCol, ui::displayWidth("輸入號碼後按 Enter > ") + 1);
        // 背景色：每一列從白底開始
        for (const auto& row : f.rows) {
            EXPECT_TRUE(row.starts_with(ui::color::BASE));
        }
    }
}

TEST(FullScreenTest, ErrorShowsOnMessageRow) {
    const ui::ScreenSize size{100, 40};
    const FullScreenOn on(size);
    const auto frames = framesOf(runTitledPage("9\n0\n"));
    ASSERT_EQ(frames.size(), 2u);
    EXPECT_EQ(plain(frames[1].rows[size.rows - 3]), "畫面上沒有這個號碼，請再試一次。");
    EXPECT_EQ(plain(frames[0].rows[size.rows - 3]), "");
}

TEST(FullScreenTest, LongPageSplitsIntoPagesShowingEveryLine) {
    for (const auto size : SIZES) {
        const std::string where = std::to_string(size.cols) + "x" + std::to_string(size.rows);
        const FullScreenOn on(size);
        constexpr std::size_t LINES = 130;
        const std::size_t perPage = size.rows - 5;  // 導覽列 2 列、訊息、說明、提示
        const std::size_t pages = (LINES + perPage - 1) / perPage;
        // 一直按「下一頁」（號碼是 LINES + 2），多按幾次也停在最後一頁
        std::string input;
        for (std::size_t i = 0; i < pages + 1; ++i) {
            input += std::to_string(LINES + 2) + "\n";
        }
        input += std::to_string(LINES + 1) + "\n";  // 上一頁
        input += "1\n" + std::to_string(LINES) + "\n0\n";  // 不在這一頁的號碼也按得到
        std::vector<int> pressed;
        const std::string out = runLongPage(input, LINES, &pressed);
        expectExactFrames(out, size, where);
        const auto frames = framesOf(out);
        std::set<std::string> seen;
        for (const auto& f : frames) {
            for (std::size_t r = 2; r + 3 < f.rows.size(); ++r) {
                if (!plain(f.rows[r]).empty()) {
                    seen.insert(plain(f.rows[r]));
                }
            }
        }
        for (std::size_t i = 1; i <= LINES; ++i) {
            EXPECT_TRUE(seen.contains(std::to_string(i) + " 第 " + std::to_string(i) + " 行")) << where << " line " << i;
        }
        EXPECT_EQ(plain(frames.front().rows[size.rows - 3]), "第 1／" + std::to_string(pages) + " 頁   " +
                                                                  std::to_string(LINES + 1) + " 上一頁   " +
                                                                  std::to_string(LINES + 2) + " 下一頁");
        EXPECT_TRUE(contains(plain(frames.back().rows[size.rows - 3]),
                             "第 " + std::to_string(pages - 1) + "／" + std::to_string(pages) + " 頁"));
        EXPECT_EQ(pressed, (std::vector<int>{1, static_cast<int>(LINES)})) << where;
    }
}

TEST(FullScreenTest, TooWideLinesAreCutWithEllipsis) {
    for (const auto size : SIZES) {
        const FullScreenOn on(size);
        std::istringstream in("0\n");
        std::ostringstream out;
        ui::Io io{in, out};
        std::string wide;
        for (int i = 0; i < 60; ++i) {
            wide += ui::paint("便當", ui::color::RED) + "🍱a";
        }
        ui::runScreen(io, [&](ui::Hotkeys&) { return ui::Block{wide, "短"}; }, {"很寬", "Wide"});
        expectExactFrames(out.str(), size, std::to_string(size.cols));
        const auto frames = framesOf(out.str());
        EXPECT_TRUE(plain(frames.front().rows[2]).ends_with("…"));
        EXPECT_EQ(plain(frames.front().rows[3]), "短");
    }
}

TEST(FullScreenTest, CountdownSitsAtRightEdge) {
    const ui::ScreenSize size{150, 45};
    const FullScreenOn on(size);
    FakeDelivery fake;
    fake.status = ui::DeliveryStatus{1, ETA_T0 + std::chrono::minutes{12}};
    ui::setDeliveryCountdownVisible(true);
    const auto frames = framesOf(runTitledPage("0\n"));
    ui::setDeliveryCountdownVisible(false);
    ASSERT_FALSE(frames.empty());
    EXPECT_TRUE(plain(frames.front().rows[1]).ends_with("約 12 分鐘送達"));
    EXPECT_EQ(ui::displayWidth(plain(frames.front().rows[1])), size.cols - 1);
}

TEST(FullScreenTest, AnimatedFramesAlsoFillWindow) {
    const ui::ScreenSize size{120, 50};
    const FullScreenOn on(size);
    const AnimationsOn animations;
    const std::string out = runLongPage("102\n1\n0\n", 100);  // 下一頁（有按下回饋）、按第 1 個、返回
    expectExactFrames(out, size, "animated");
    EXPECT_GE(framesOf(out).size(), 4u);  // 第一頁、按下回饋、第二頁、按下回饋、…
    EXPECT_FALSE(waits.empty());
}

// ── 全螢幕：ui 自己的畫面 ──

namespace {

std::string runIo(const std::string& input, const std::function<void(ui::Io&)>& body) {
    std::istringstream in(input);
    std::ostringstream out;
    ui::Io io{in, out};
    body(io);
    return out.str();
}

// 終端機回報視窗大小的那一行
std::string reportOf(ui::ScreenSize size) {
    return "\x1b[" + std::to_string(size.rows) + ";" + std::to_string(size.cols) + "R";
}

}  // namespace

TEST(FullScreenTest, UiPagesFillWindowInBothLanguages) {
    for (const auto lang : {ui::Lang::Zh, ui::Lang::En}) {
        ui::setLang(lang);
        for (const auto size : SIZES) {
            const std::string where = std::to_string(size.cols) + "x" + std::to_string(size.rows) +
                                      (lang == ui::Lang::Zh ? " zh" : " en");
            const FullScreenOn on(size);
            // 入口：開場偵測回報這個大小，按 Enter 開始
            const std::string app = runIo(reportOf(size) + "\n0\n", ui::runApp);
            expectExactFrames(app, size, "entry " + where);
            EXPECT_EQ(ui::screenSize(), size);
            // 前台首頁、後台首頁
            expectExactFrames(runIo("0\n", [](ui::Io& io) { ui::runScreen(io, ui::renderFrontend, {"首頁", "Home"}); }),
                              size, "front " + where);
            expectExactFrames(runIo("0\n", [](ui::Io& io) { ui::runScreen(io, ui::renderBackend, {"後台首頁", "Dashboard"}); }),
                              size, "back " + where);
            // 不是選單的一頁（「功能還沒開放」用的 showPage）：框拉滿、提示在最後一列。
            // 這裡不經過 openFeature：前面的測試（pressAll）已經幫每個功能註冊了假的處理函式
            std::optional<std::string> answer;
            const std::string page = runIo("好\n", [&](ui::Io& io) {
                answer = ui::showPage(io, ui::box({"", "敬請期待", ""}, ui::screenWidth(), ui::color::LINE, "轉盤"),
                                      "按 Enter 返回 > ");
            });
            expectExactFrames(page, size, "page " + where);
            EXPECT_EQ(answer, "好");
            EXPECT_EQ(plain(framesOf(page).front().rows[size.rows - 1]), "按 Enter 返回 >");
        }
    }
    ui::setLang(ui::Lang::Zh);
}

TEST(FullScreenTest, HomePagesHaveRedetectButtonLast) {
    const FullScreenOn on({100, 40});
    for (const auto render : {ui::renderFrontend, ui::renderBackend}) {
        ui::Hotkeys keys;
        const ui::Block screen = render(keys);
        // 最後一行是「重新偵測畫面大小」，號碼是最後一個
        EXPECT_TRUE(contains(screen.back(), "重新偵測畫面大小"));
        EXPECT_EQ(buttonNumbers(screen).back(), (std::vector<int>{static_cast<int>(keys.size())}));
    }
    // 全螢幕關閉時沒有這個按鈕
    ui::setFullScreenEnabled(false);
    ui::Hotkeys keys;
    for (const auto& line : ui::renderFrontend(keys)) {
        EXPECT_FALSE(contains(line, "重新偵測"));
    }
}

TEST(FullScreenTest, RedetectChangesLayoutSize) {
    const FullScreenOn on({100, 40});
    ui::Hotkeys keys;
    ui::renderFrontend(keys);
    const std::string redetect = std::to_string(keys.size());
    // 首頁 → 重新偵測（回報 150×50）→ 首頁 → 重新偵測（終端機沒回報）→ 首頁 → 離開
    const std::string out = runIo(redetect + "\n" + reportOf({150, 50}) + "\n" + redetect + "\n\n0\n",
                                  [](ui::Io& io) { ui::runScreen(io, ui::renderFrontend, {"首頁", "Home"}); });
    const auto frames = framesOf(out);
    ASSERT_EQ(frames.size(), 3u);
    const std::vector<ui::ScreenSize> expected = {{100, 40}, {150, 50}, {100, 40}};
    for (std::size_t f = 0; f < frames.size(); ++f) {
        ASSERT_EQ(frames[f].rows.size(), expected[f].rows) << f;
        for (const auto& row : frames[f].rows) {
            EXPECT_EQ(ui::displayWidth(row), expected[f].cols - 1) << f;
        }
    }
    EXPECT_TRUE(contains(out, "按 Enter 重新偵測畫面大小"));
}

TEST(FullScreenTest, StartPromptShowsBeforeSplashAndStartsWithRedirectedInput) {
    const FullScreenOn on({100, 40});
    {
        const AnimationsOn animations;
        waits.clear();
        const std::string out = runIo(reportOf({120, 45}) + "\n0\n", ui::runApp);
        // 顯示提示後先等 0.5 秒才送查詢（等 Windows Terminal 把視窗放大），開場動畫的每一格在那之後
        ASSERT_FALSE(waits.empty());
        EXPECT_EQ(waits.front(), std::chrono::microseconds{std::chrono::milliseconds{500}});
        // 先清畫面，提示在第 20 列、用 100×40 估計置中（99 欄裡 12 格寬的字，左邊 43 格）
        const auto prompt = out.find("\x1b[20;1H" + std::string(43, ' ') + ui::paint("按 Enter 開始", ui::color::GRAY));
        ASSERT_NE(prompt, std::string::npos);
        ASSERT_NE(out.find("\x1b[38;5;254m"), std::string::npos);
        EXPECT_LT(prompt, out.find("\x1b[38;5;254m"));  // 開場動畫（最淡那一格）在提示之後
        // 提示之後才隱藏文字、要求回報；讀完先恢復顏色再清畫面
        const auto hide = out.find("\x1b[8;38;5;231m", prompt);
        ASSERT_NE(hide, std::string::npos);
        const auto request = out.find("\x1b[999;999H\x1b[6n\x1b[?6n", hide);
        ASSERT_NE(request, std::string::npos);
        const auto restore = out.find(ui::color::BASE, request);
        ASSERT_NE(restore, std::string::npos);
        EXPECT_EQ(out.find("\x1b[2J", request), restore + std::string(ui::color::BASE).size() +
                                                      std::string(ui::color::BASE).size());
        // 開場動畫用偵測到的 120×45：每一列都置中在 119 欄裡、剛好 45 列
        const auto logo = out.find("NTU Food Order", request);
        ASSERT_NE(logo, std::string::npos);
        const auto lineStart = out.rfind('\n', logo) + 1;
        const std::string line = out.substr(lineStart, out.find('\n', logo) - lineStart);
        EXPECT_EQ(ui::displayWidth(line), 119u) << line;
        expectExactFrames(out, {120, 45}, "after splash");
    }
    // 輸入重導向：第一行「1」不是回報，用 100×40，「1」直接進前台
    ui::setFrontendAccessHandlers([](ui::Io&) { return true; }, [] {});
    const std::string redirected = runIo("1\n0\n0\n", ui::runApp);
    ui::setFrontendAccessHandlers({}, {});
    EXPECT_TRUE(contains(redirected, "為你推薦"));
    expectExactFrames(redirected, {100, 40}, "redirected");
    // 偵測時輸入結束：直接離開、恢復終端機
    EXPECT_TRUE(runIo("", ui::runApp).ends_with("\x1b[0m\x1b[2J\x1b[3J\x1b[H"));
}

// 直接按 Enter（空白輸入）：任何選單畫面都重新讀資料再重畫同一頁，不顯示錯誤；說明列有「Enter 重新整理」、最後更新時間
TEST(RefreshOnEnterTest, BlankEnterRefreshesAndKeepsPage) {
    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    static int value = 0;  // 假裝是另一個視窗會改的資料檔
    static int loaded = 0;
    value = 1;
    loaded = 0;
    ui::addDataRefresher([] { loaded = value; });
    const auto base = std::chrono::system_clock::now();
    auto now = base;
    ui::setClock([&now] { return now; });
    const std::string firstTime = ui::lastUpdatedText();
    std::size_t page = 0;
    std::vector<std::string> shown;
    // 「2」換到第 2 頁；另一個視窗改資料、時間過了 75 秒後直接按 Enter
    std::string input = "2\n";
    std::istringstream in(input + "\n" + "  \n" + "0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    loaded = value;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        shown.push_back("第 " + std::to_string(page + 1) + " 頁 資料 " + std::to_string(loaded));
        keys.add([&](ui::Io&) { page = 0; });
        keys.add([&](ui::Io&) {
            page = 1;
            value = 2;  // 換頁之後另一個視窗存了新資料
            now = base + std::chrono::seconds{75};
        });
        return ui::Block{shown.back()};
    });
    ui::setClock({});
    ui::setAnimationsEnabled(true);
    ASSERT_EQ(shown.size(), 4U);
    EXPECT_EQ(shown[1], "第 2 頁 資料 1");  // 換頁本身不重新讀
    EXPECT_EQ(shown[2], "第 2 頁 資料 2");  // 直接按 Enter：看到新資料、停在同一頁
    EXPECT_EQ(shown[3], "第 2 頁 資料 2");  // 只有空白也算直接按 Enter
    const std::string text = out.str();
    EXPECT_FALSE(contains(text, "畫面上沒有這個號碼"));
    EXPECT_TRUE(contains(text, "重新整理"));
    EXPECT_TRUE(contains(text, firstTime));
    now = base + std::chrono::seconds{75};
    ui::setClock([&now] { return now; });
    const std::string laterTime = ui::lastUpdatedText();
    ui::setClock({});
    EXPECT_NE(firstTime, laterTime);
    EXPECT_TRUE(contains(text, laterTime));  // 最後更新時間跟著變
}

// 填寫畫面（readLine、readInt）的空白輸入維持原本用途：readLine 回傳空字串、readInt 提示重新輸入，不會重新整理
TEST(RefreshOnEnterTest, FormBlankInputKeepsMeaning) {
    ui::setLang(ui::Lang::Zh);
    static int calls = 0;
    calls = 0;
    ui::addDataRefresher([] { ++calls; });
    std::istringstream in("\n\n5\n");
    std::ostringstream out;
    ui::Io io{in, out};
    EXPECT_EQ(ui::readLine(io, "備註 > "), std::optional<std::string>{""});
    EXPECT_EQ(ui::readInt(io, "數量 > ", 1, 9), std::optional<int>{5});
    EXPECT_TRUE(contains(out.str(), "請輸入"));
    EXPECT_EQ(calls, 0);
}

// 「~」：首頁裡面任何畫面（選單、填寫）輸入 ~ 都回到首頁；只有整行剛好是 ~ 才算，「~abc」照常回傳；
// 還沒進首頁（入口、登入）時 ~ 是一般文字
TEST(GoHomeTest, TildeReturnsToHomeFromAnyDepth) {
    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    {
        std::istringstream in("~\n");
        std::ostringstream out;
        ui::Io io{in, out};
        EXPECT_EQ(ui::readLine(io, "> "), std::optional<std::string>{"~"});  // 不在首頁裡
        EXPECT_FALSE(contains(out.str(), "回首頁"));
    }
    int homeRenders = 0;
    std::optional<std::string> typed;
    bool saved = false;
    // 首頁 1 → 選單 1 → 填寫：先輸入「~abc」（照常回傳），再輸入「 ~ 」回首頁；選單 1 → 選單 ~ 回首頁；最後 0 離開
    std::istringstream in("1\n1\n~abc\n ~ \n1\n~\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runHome(io, [&](ui::Hotkeys& keys) {
        ++homeRenders;
        keys.add([&](ui::Io& inner) {
            ui::runScreen(inner, [&](ui::Hotkeys& menuKeys) {
                menuKeys.add([&](ui::Io& form) {
                    typed = ui::readLine(form, "備註 > ");
                    ui::readLine(form, "確認 > ");
                    saved = true;  // 回首頁時不會走到這裡
                });
                return ui::Block{"選單"};
            });
        });
        return ui::Block{"首頁"};
    }, {"首頁", "Home"});
    ui::setAnimationsEnabled(true);
    EXPECT_EQ(typed, std::optional<std::string>{"~abc"});
    EXPECT_FALSE(saved);
    EXPECT_EQ(homeRenders, 3);  // 進來、兩次 ~ 回來
    EXPECT_TRUE(ui::pagePath().empty());  // 導覽列的頁面路徑都有拿掉
    EXPECT_TRUE(contains(out.str(), "~ 回首頁"));
}

// 最後更新時間用 setClock 的時間，格式 HH:MM:SS
TEST(RefreshOnEnterTest, LastUpdatedTextFollowsClock) {
    ui::setLang(ui::Lang::Zh);
    const auto base = std::chrono::system_clock::now();
    auto now = base;
    ui::setClock([&now] { return now; });
    const std::string first = ui::lastUpdatedText();
    now = base + std::chrono::seconds{75};
    const std::string later = ui::lastUpdatedText();
    ui::setClock({});
    EXPECT_EQ(first.rfind("最後更新 ", 0), 0U);
    EXPECT_EQ(first.size(), std::string("最後更新 ").size() + 8);
    EXPECT_EQ(first[first.size() - 3], ':');
    EXPECT_NE(first, later);
}

// 首頁底列購物車：每次重畫（包含直接按 Enter 重新整理）都重新問 provider；件數 0 顯示「購物車是空的」，算不出金額只顯示件數
TEST(HomeTest, CartSummaryComesFromProviderOnEveryRedraw) {
    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    static ui::CartSummary current;  // 假裝是 cart 模組裡目前的購物車
    current = {};
    ui::setCartSummaryProvider([] { return current; });
    std::istringstream in("1\n\n0\n");  // 1：「另一個地方」加了餐點；直接按 Enter 重新整理；0 離開
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runHome(io, [](ui::Hotkeys& keys) {
        keys.add([](ui::Io&) { current = {2, 230 + 1000}; });
        ui::Block screen = ui::renderFrontend(keys);
        return screen;
    }, {"首頁", "Home"});
    ui::setAnimationsEnabled(true);
    const std::string text = std::regex_replace(out.str(), std::regex("\x1b\\[[0-9;]*m"), "");
    const std::size_t empty = text.find("🛒 購物車是空的");
    const std::size_t filled = text.find("🛒 2 件 $1,230");
    EXPECT_NE(empty, std::string::npos);
    EXPECT_NE(filled, std::string::npos);
    EXPECT_LT(empty, filled);
    EXPECT_EQ(text.find("2 件 $230"), std::string::npos);  // 以前寫死的示範數字不見了

    current = {3, std::nullopt};  // 算不出金額
    ui::Hotkeys keys;
    std::string screen;
    for (const auto& line : ui::renderFrontend(keys)) {
        screen += std::regex_replace(line, std::regex("\x1b\\[[0-9;]*m"), "") + "\n";
    }
    EXPECT_NE(screen.find("🛒 3 件   "), std::string::npos);
    ui::setCartSummaryProvider({});
}

namespace {

std::string homePlainText() {
    ui::Hotkeys keys;
    std::string text;
    for (const auto& line : ui::renderFrontend(keys)) {
        text += std::regex_replace(line, std::regex("\x1b\\[[0-9;]*m"), "") + "\n";
    }
    return text;
}

int numberBefore(const std::string& text, const std::string& label) {
    std::smatch match;
    if (!std::regex_search(text, match, std::regex("(\\d+) " + label))) {
        return 0;
    }
    return std::stoi(match[1].str());
}

}  // namespace

// 「再點一次」固定 4 格：0、1、4 筆訂單時，排行榜和購物車的號碼都一樣；沒有訂單顯示「還沒有訂單」
TEST(HomeTest, OrderAgainKeepsFourSlotsAndStableNumbers) {
    ui::setLang(ui::Lang::Zh);
    static std::vector<ui::PastOrder> orders;
    ui::setOrderAgainProvider([] { return orders; });
    std::vector<int> rankNumbers;
    std::vector<int> cartNumbers;
    for (const std::size_t count : {0u, 1u, 4u}) {
        orders.clear();
        for (std::size_t i = 0; i < count; ++i) {
            orders.push_back({"店" + std::to_string(i), "餐" + std::to_string(i), 50});
        }
        const std::string text = homePlainText();
        rankNumbers.push_back(numberBefore(text, "🏆"));
        cartNumbers.push_back(numberBefore(text, "🛒"));
        EXPECT_EQ(text.find("還沒有訂單") != std::string::npos, count == 0) << count;
        EXPECT_EQ(text.find("（空）") != std::string::npos, count < 4) << count;
    }
    ui::setOrderAgainProvider({});
    EXPECT_GT(rankNumbers[0], 0);
    EXPECT_EQ(rankNumbers[0], rankNumbers[1]);
    EXPECT_EQ(rankNumbers[0], rankNumbers[2]);
    EXPECT_EQ(cartNumbers[0], cartNumbers[2]);
}

// 📍 位置名稱：provider 給的名字太長也不會超出畫面（100×40、160×45）；給空字串時用原本的名稱
TEST(HomeTest, LocationFromProviderFitsScreen) {
    ui::setLang(ui::Lang::Zh);
    static std::string location;
    ui::setLocationProvider([] { return location; });
    location = "公館";
    EXPECT_NE(homePlainText().find("📍 公館 ▾"), std::string::npos);
    location = "";
    EXPECT_NE(homePlainText().find("📍 台大總圖 ▾"), std::string::npos);
    location = std::string(60, 'x') + "很長很長的地名很長很長的地名";
    for (const ui::ScreenSize size : {ui::ScreenSize{100, 40}, ui::ScreenSize{160, 45}}) {
        FullScreenOn fullScreen(size);
        ui::Hotkeys keys;
        for (const auto& line : ui::renderFrontend(keys)) {
            EXPECT_LE(ui::displayWidth(line), ui::screenWidth()) << size.cols << " " << line;
        }
    }
    ui::setLocationProvider({});
}

// 推薦店家卡：provider 每次重畫都重新問；之後再呼叫 setRecommended 就以它為準
TEST(HomeTest, RecommendedProviderAndSetRecommended) {
    ui::setLang(ui::Lang::Zh);
    static int calls = 0;
    calls = 0;
    ui::setRecommendedProvider([] {
        ++calls;
        return std::vector<ui::StoreCard>{{"🍱", "提供者的店", 43, 7, 20, 15, 600, ""}};
    });
    const std::string first = homePlainText();
    EXPECT_NE(first.find("提供者的店"), std::string::npos);
    EXPECT_NE(first.find("⭐ 4.3 (7)"), std::string::npos);
    homePlainText();
    EXPECT_EQ(calls, 2);
    ui::setRecommended({{"🍜", "直接設定的店", 0, 0, 15, 25, 900, ""}});
    const std::string after = homePlainText();
    EXPECT_EQ(calls, 2);
    EXPECT_NE(after.find("直接設定的店"), std::string::npos);
    EXPECT_NE(after.find("尚無評論"), std::string::npos);
    ui::setRecommended({});
}

// 推薦卡距離 0 m 顯示「就在附近」（英文 Nearby），其他距離照原本顯示公尺數
TEST(HomeTest, ZeroDistanceCardShowsNearby) {
    ui::setRecommended({{"🍱", "附近的店", 0, 0, 15, 15, 0, ""}, {"🍜", "遠一點的店", 0, 0, 20, 25, 658, ""}});
    ui::setLang(ui::Lang::Zh);
    std::string text = homePlainText();
    EXPECT_NE(text.find("外送 $15 · 就在附近"), std::string::npos);
    EXPECT_NE(text.find("外送 $25 · 658 m"), std::string::npos);
    EXPECT_EQ(text.find(" · 0 m"), std::string::npos);
    ui::setLang(ui::Lang::En);
    text = homePlainText();
    EXPECT_NE(text.find("Fee $15 · Nearby"), std::string::npos);
    EXPECT_NE(text.find("Fee $25 · 658 m"), std::string::npos);
    ui::setLang(ui::Lang::Zh);
    for (const ui::ScreenSize size : {ui::ScreenSize{100, 40}, ui::ScreenSize{160, 45}}) {
        FullScreenOn fullScreen(size);
        ui::Hotkeys keys;
        bool found = false;
        for (const auto& line : ui::renderFrontend(keys)) {
            found = found || line.find("就在附近") != std::string::npos;
            EXPECT_LE(ui::displayWidth(line), ui::screenWidth()) << size.cols << " " << line;
        }
        EXPECT_TRUE(found) << size.cols;
    }
    ui::setRecommended({});
}

// 可以打字的畫面：不在畫面上的數字（例如搜尋「85」找 85度C）交給 onText；畫面上有的號碼照樣是按鈕，0 返回
TEST(RunScreenTest, OnTextReceivesNumbersThatAreNotButtons) {
    ui::setLang(ui::Lang::Zh);
    std::istringstream in("85\n-1\n50\n1\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    std::vector<std::string> texts;
    int pressed = 0;
    ui::runScreen(
        io, [&](ui::Hotkeys& keys) { return ui::Block{keys.add([&](ui::Io&) { ++pressed; }) + " 一"}; }, {},
        [&](ui::Io&, const std::string& text) { texts.push_back(text); });
    EXPECT_EQ(texts, (std::vector<std::string>{"85", "-1", "50"}));
    EXPECT_EQ(pressed, 1);
    EXPECT_EQ(out.str().find("沒有這個號碼"), std::string::npos);
}

// 按 L 切換語言後，說明列的「最後更新」馬上換成「Updated」，時間不變
TEST(RunScreenTest, LanguageToggleRelabelsLastUpdated) {
    ui::setLang(ui::Lang::Zh);
    std::chrono::system_clock::time_point now = std::chrono::sys_days{std::chrono::December / 22 / 2026} +
                                               std::chrono::hours{1} + std::chrono::minutes{2} +
                                               std::chrono::seconds{3};
    ui::setClock([&now] { return now; });
    const std::string out = capture("L\n0\n", [&now](ui::Io& io) {
        ui::runScreen(io, [&now](ui::Hotkeys&) {
            now += std::chrono::minutes{5};  // 重畫時時鐘已經走了，顯示的仍是上次讀資料的時間
            return ui::Block{"內容"};
        });
    });
    ui::setClock({});
    const auto toggled = out.find("Back / Exit");
    ASSERT_NE(toggled, std::string::npos) << out;
    const std::string after = out.substr(toggled);
    EXPECT_NE(after.find("Updated 09:02:03"), std::string::npos) << after;
    EXPECT_EQ(after.find("最後更新"), std::string::npos) << after;
}

// 導覽列：「店名｜餐點」的選擇不放進導覽列；第一頁的標題跟功能名稱一樣時不重複
TEST(BreadcrumbTest, NoItemNameAndNoRepeatedTitle) {
    ui::registerFeature(ui::Feature::Favorites, [](ui::Io& io) {
        ui::runScreen(io, [](ui::Hotkeys&) { return ui::Block{"收藏內容"}; }, {"收藏店家", "Favorites"});
    });
    const std::string out = capture("1\n0\n0\n", [](ui::Io& io) {
        ui::runScreen(io, [](ui::Hotkeys& keys) {
            return oneButton(keys, "首頁內容", ui::opener(ui::Feature::Favorites, "椰林雞腿便當｜雞腿便當"));
        }, HOME);
    });
    EXPECT_TRUE(contains(out, barLine("首頁 › 收藏店家") + "收藏內容")) << out;
    EXPECT_FALSE(contains(out, "收藏店家 › 收藏店家"));
    EXPECT_FALSE(contains(out, "雞腿便當｜"));
    EXPECT_TRUE(ui::pagePath().empty());
}
