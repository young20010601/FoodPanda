#ifndef UI_WIDGETS_H
#define UI_WIDGETS_H

#include <chrono>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ui {

// 介面語言（前台「英文介面」功能）
enum class Lang { Zh, En };
void setLang(Lang lang);
Lang lang();
// 依目前語言回傳中文或英文字串
std::string t(const std::string& zh, const std::string& en);

// 所有畫面都透過 Io 讀寫，測試時可以換成 stringstream
struct Io {
    std::istream& in;
    std::ostream& out;
};

// ANSI 顏色碼：白底主題（像 Uber App），全部用 256 色，Windows Terminal、VS Code 都支援
namespace color {
constexpr const char* BASE = "\x1b[0;38;5;235;48;5;231m";  // 預設：深灰字、白底
constexpr const char* RESET = BASE;                          // paint 結尾回到白底，不是終端機原色
constexpr const char* BOLD = "\x1b[1;38;5;16m";              // 粗體黑字
constexpr const char* KEY = "\x1b[1;38;5;166m";              // 按鈕號碼：粗體橘字
constexpr const char* RED = "\x1b[38;5;160m";
constexpr const char* GREEN = "\x1b[38;5;28m";
constexpr const char* YELLOW = "\x1b[38;5;136m";             // 金色（白底上的黃色看不清楚）
constexpr const char* BLUE = "\x1b[38;5;25m";
constexpr const char* MAGENTA = "\x1b[38;5;162m";
constexpr const char* CYAN = "\x1b[38;5;30m";
constexpr const char* GRAY = "\x1b[38;5;244m";               // 次要文字
constexpr const char* LINE = "\x1b[38;5;250m";               // 卡片框線：淡灰
constexpr const char* DARK_BAR = "\x1b[1;38;5;231;48;5;16m"; // 黑底白字：標題列、主要按鈕
constexpr const char* NAVY_BAR = "\x1b[1;38;5;231;48;5;24m"; // 深藍底白字：後台標題列
constexpr const char* KEY_PRESSED = "\x1b[1;38;5;231;48;5;166m";  // 按下的號碼：橘底白字
constexpr const char* PRESSED_BASE = "\x1b[0;38;5;235;48;5;223m"; // 按下的卡片底色：深灰字、淡橘底
}  // namespace color

std::string paint(const std::string& text, const char* code);
// 清畫面（含捲動紀錄）並把整個畫面塗成白底：輸出 color::BASE + \x1b[2J\x1b[3J\x1b[H
void clearScreen(std::ostream& out);
// 離開程式前呼叫：恢復終端機原本的顏色，並清畫面（含捲動紀錄）
void restoreTerminal(std::ostream& out);

// 終端機顯示寬度：中日韓全形字、emoji 算 2 格，ANSI 跳脫序列算 0 格
std::size_t displayWidth(std::string_view text);
// 補空白到指定顯示寬度（已經超過就原樣回傳）
std::string padRight(const std::string& text, std::size_t width);
// 置中到指定顯示寬度
std::string center(const std::string& text, std::size_t width);
// 截斷到指定顯示寬度，超過時結尾改成「…」（只用在沒有顏色碼的文字）
std::string fit(const std::string& text, std::size_t width);
// 跟 fit 一樣截斷加「…」，但可以有顏色碼：顏色碼不算寬度、照樣保留，結尾補 color::BASE 回到白底
std::string fitColored(const std::string& text, std::size_t width);

// 畫面標題列
void printHeader(std::ostream& out, const std::string& title);
// 中文也能對齊的表格
std::string renderTable(const std::vector<std::string>& headers,
                        const std::vector<std::vector<std::string>>& rows);

// ── 排版 ──
// 一個區塊就是幾行文字，可以加框、左右並排
using Block = std::vector<std::string>;
// 每行補到 width 寬，加上圓角框線；title 會嵌在上框線
Block box(const Block& content, std::size_t width, const char* borderColor, const std::string& title = "");
// 多個區塊左右並排，中間隔 gap 格；高度不同時下方補空白
Block beside(const std::vector<Block>& blocks, std::size_t gap = 1);
// 一條水平分隔線
std::string rule(std::size_t width);

// ── 輸入 ──
// 顯示提示文字，再用 common::readLine 讀一行；輸入結束（EOF）回傳 nullopt。
// 讀到的文字會先去掉終端機的游標位置回報（見 detectScreenSize）；
// 偵測畫面大小時使用者多打的文字會留給下一次 readLine
// 讀數字請用 common::readInt / common::parseInt（AGENTS.md 規定）
// 一鍵回首頁：在前台或後台首頁裡面（runHome 執行期間），整行去掉前後空白後剛好是「~」就丟出 GoHome，
// 一路回到首頁（中間的畫面都當作取消，不存檔）；提示文字前面會加上灰色的「~ 回首頁」。
// 入口和登入畫面還沒進首頁，「~」照一般文字回傳
std::optional<std::string> readLine(Io& io, const std::string& prompt);
// 讀一個 minimum～maximum 的整數（用 readLine 讀、common::parseInt 解析）；不在範圍內就提示重新輸入。
// 輸入結束（EOF）回傳 nullopt；跟 readLine 一樣，首頁裡輸入「~」會回首頁
std::optional<int> readInt(Io& io, const std::string& prompt, int minimum, int maximum);
// 「按 Enter 繼續」
void waitEnter(Io& io);
// 輸入「~」時丟出的例外，由 runHome 接住後重畫首頁；各模組不要接它
struct GoHome {};

// 重新讀資料：各模組註冊重新讀自己資料檔的函式（只在檔案有變時才換資料）。
// 每次畫首頁之前、任何畫面直接按 Enter（空白輸入）時都會全部呼叫一次
void addDataRefresher(std::function<void()> refresher);
void refreshData();

// 畫面上可以「按」的東西：每加一個動作就配一個號碼
using Action = std::function<void(Io&)>;
class Hotkeys {
public:
    // 登記一個動作，回傳上了色的號碼，直接放進畫面文字裡；
    // 號碼等於 setPressed 設定的號碼時改用 color::KEY_PRESSED（顯示寬度不變）
    std::string add(Action action);
    std::size_t size() const { return actions_.size(); }
    // 執行第 number 個動作（從 1 開始），號碼不存在回傳 false
    bool press(Io& io, int number) const;
    // 「按下」回饋用：標記哪個號碼正被按下，0 表示沒有
    void setPressed(int number) { pressed_ = number; }
    // 下一次 add 會拿到的號碼
    int nextNumber() const { return static_cast<int>(actions_.size()) + 1; }
    bool isPressed(int number) const { return pressed_ != 0 && number == pressed_; }

private:
    std::vector<Action> actions_;
    int pressed_ = 0;
};

// 把一段文字改成「按下」的淡橘底：裡面的 color::BASE 都換成 color::PRESSED_BASE，
// 開頭加 PRESSED_BASE、結尾加 BASE（避免底色延伸到後面的區塊）；顯示寬度不變
std::string pressedStyle(const std::string& text);

// 一張卡片對應一個號碼：登記 action，並把號碼放在跟原本手寫時一樣的位置——
// 有 title 時放在 title 前面（「號碼 title」），沒有 title 時放在第一個非空白行前面（「號碼 內容」）。
// 這張卡片被按下時，框線改成 color::KEY、整張卡片底色變淡橘（pressedStyle）
Block card(Hotkeys& keys, Action action, const Block& content, std::size_t width, const char* borderColor,
           const std::string& title = "");

// ── 麵包屑導覽列 ──
// 一頁的標題（中英文）；zh 空白表示沒有標題，en 空白時英文介面也用 zh
struct PageTitle {
    std::string zh;
    std::string en;
};
// 目前所在的頁面路徑（由外到內）。runScreen 傳了標題、openFeature 進入功能時會自動加入，離開時移除
void pushPageTitle(const PageTitle& title);
void popPageTitle();
const std::vector<PageTitle>& pagePath();
// 把路徑排成導覽列文字（目前語言，用「 › 」隔開）；超過 width 時從左邊省略，開頭加「…」
std::string breadcrumbText(const std::vector<PageTitle>& path, std::size_t width);

// ── 外送倒數（前台導覽列那一行的右邊）──
// 進行中的外送：哪一筆訂單、預計何時送達
struct DeliveryStatus {
    int orderId = 0;
    std::chrono::system_clock::time_point arrival;
};
// 由負責訂單的模組註冊：回傳目前登入顧客進行中的外送，沒有就回傳 nullopt。
// 前台的 runScreen 每次重畫（換頁、按 Enter）時呼叫一次，算出最新的剩餘時間：
// 還沒到顯示「🛵 外送中・約 N 分鐘送達」（N 無條件進位），到了顯示「🛵 已送達」一次（同一筆訂單只顯示一次）。
// 沒註冊或回傳 nullopt 時什麼都不加，畫面跟沒有這個功能時一樣；傳空的 function 取消註冊
using DeliveryProvider = std::function<std::optional<DeliveryStatus>()>;
void setDeliveryProvider(DeliveryProvider provider);
bool hasDeliveryProvider();
// 現在時間，預設 std::chrono::system_clock::now；測試換成假的時間，傳空的 function 恢復預設
using Clock = std::function<std::chrono::system_clock::time_point()>;
void setClock(Clock clock);
// 「最後更新 HH:MM:SS」：用 setClock 的時間換成台灣時間（UTC+8，跟 schedule::nowTaipei 一樣），給可以按 Enter 重新整理的畫面顯示
std::string lastUpdatedText();
// 外送倒數只在前台顯示：runFrontend 期間開啟，後台、入口畫面不顯示
void setDeliveryCountdownVisible(bool visible);
// 這次重畫算出的外送狀態（runScreen 每次重畫前更新），首頁底列用它跟導覽列顯示一樣的內容
enum class DeliveryPhase { None, OnTheWay, Delivered };
struct DeliveryView {
    DeliveryPhase phase = DeliveryPhase::None;
    int minutes = 0;  // OnTheWay 時的剩餘分鐘
};
DeliveryView currentDelivery();

// 畫面迴圈：每次呼叫 render 重畫，讀「號碼 + Enter」執行對應動作；
// 0 返回、L 切換語言（號碼用 color::KEY 標示），輸入結束（EOF）也會返回。
// 換到新畫面時（剛進來、或從別的畫面回來）一行一行由上往下輸出（頁面轉場）；
// 輸入有效號碼時，先用 setPressed 重畫一次「按下」的樣子，停 pressDelay() 再執行動作。
// title（選填）：這頁的標題，會加進頁面路徑，畫面最上方先空一行，再顯示灰色導覽列「首頁 › 菜單 › 店名」。
// 沒傳 title 的畫面不顯示導覽列，維持原樣；只有 openFeature 進入功能後的第一個 runScreen
// 會用 openFeature 自動加的標題（功能名稱、選中的項目）顯示導覽列。
// onText（選填）：讓畫面也能輸入文字（例如搜尋）。有傳時，畫面上有的號碼照舊是按鈕（0 返回），不在範圍內的數字也當文字，
// 去掉前後空白後剛好是 L／l 才切換語言，其他輸入（包含空白輸入）去掉前後空白後交給 onText，
// 輸入提示改成「輸入關鍵字或號碼後按 Enter >」；沒傳時行為完全不變
// 直接按 Enter（空白輸入）：refreshData() 重新讀資料後重畫同一頁（分頁頁碼不變），底部說明列顯示
// 「Enter 重新整理」和「最後更新 HH:MM:SS」；有傳 onText 的畫面重新讀資料後把空字串交給 onText。
// 「~」：見 readLine，非首頁畫面的說明列顯示「~ 回首頁」
using TextHandler = std::function<void(Io&, const std::string&)>;
void runScreen(Io& io, const std::function<Block(Hotkeys&)>& render, const PageTitle& title = {},
               const TextHandler& onText = {});
// 前台、後台首頁的畫面迴圈：跟 runScreen 一樣，另外接住 GoHome（任何畫面輸入「~」）後重畫首頁；
// 每次畫首頁前先釋放重新讀檔時留著的舊資料（見 common::retire），再 refreshData()，
// 讀完才算外送倒數，倒數跟畫面上其他資料一樣新
void runHome(Io& io, const std::function<Block(Hotkeys&)>& render, const PageTitle& title);
// 按下回饋停留的時間，預設 150 毫秒；測試設成 0
void setPressDelay(std::chrono::milliseconds delay);
std::chrono::milliseconds pressDelay();
// 所有動畫（頁面轉場、按下回饋）的總開關，預設開；測試程式啟動時關掉
void setAnimationsEnabled(bool enabled);
bool animationsEnabled();
// 動畫要等待時呼叫的函式，預設是 std::this_thread::sleep_for；
// 測試可以換成只記錄等待時間的假函式，不用真的等。傳空的函式（nullptr）恢復預設
using Sleeper = std::function<void(std::chrono::microseconds)>;
void setSleeper(Sleeper sleeper);
// 動畫等待：呼叫 setSleeper 設定的函式（預設 std::this_thread::sleep_for）
void sleepFor(std::chrono::microseconds duration);

// ── 全螢幕：每一頁填滿偵測到的視窗大小 ──
// 視窗大小（欄 × 列）
struct ScreenSize {
    std::size_t cols = 0;
    std::size_t rows = 0;
    bool operator==(const ScreenSize&) const = default;
};
constexpr ScreenSize DEFAULT_SCREEN{100, 40};  // 偵測不到或視窗太小時用的大小，也是最小值
constexpr ScreenSize MAX_SCREEN{250, 80};      // 比這個大就縮到這個大小
constexpr std::size_t LEGACY_WIDTH = 92;       // 全螢幕關閉時的畫面寬度（以前的固定寬度）
// 全螢幕總開關，預設開；tests/ui_test.cpp 一啟動就關掉，組員模組的測試輸出跟以前一樣
void setFullScreenEnabled(bool enabled);
bool fullScreenEnabled();
// 目前的視窗大小（偵測結果，或 setScreenSize 設定的）
ScreenSize screenSize();
void setScreenSize(ScreenSize size);
// 排版用的寬度、高度：全螢幕時寬度是視窗寬度減 1（最後一欄不寫字，避免剛好寫滿一列時終端機自動換行而跑版）、
// 高度是視窗高度；關閉時寬度是 92、高度是 0（不限）
std::size_t screenWidth();
std::size_t screenHeight();
// 解析終端機回報的游標位置「ESC [ 列 ; 欄 R」：一行裡有好幾個時取最後一個；
// 沒有、格式不完整、數字是 0 或超過 4 位數時回傳 nullopt
std::optional<ScreenSize> parseCursorReport(std::string_view line);
// 去掉一行裡所有的游標位置回報（回報晚到、混進下一行輸入時用）
std::string stripCursorReports(std::string_view line);
// 依偵測結果決定要用的大小：偵測不到或比 100×40 小用 100×40，比 250×80 大的那一邊縮到 250 或 80
ScreenSize chooseScreenSize(std::optional<ScreenSize> reported);
// 偵測視窗大小：在游標所在的位置顯示 prompt（例如「按 Enter 開始」，不清畫面），接著隱藏文字（回顯的回報看不到），送出 \x1b[999;999H\x1b[6n\x1b[?6n
// 要求終端機回報游標位置（游標會停在右下角，回報的列、欄就是視窗大小），游標再回到 prompt 後面；
// 讀一行解析後設定 screenSize，最後清畫面（含捲動紀錄），終端機回顯在畫面上的回報不會留下。
// 那一行除了回報之外的文字會留給下一次 readLine（輸入重導向時第一行仍然是畫面的輸入）。
// 偵測到的視窗比 100×40 小時，提示放大後到首頁重新偵測。輸入結束（EOF）回傳 false
bool detectScreenSize(Io& io, const std::string& prompt);
// 不是選單的一頁（例如「功能還沒開放」）：清畫面印出 content，再顯示 prompt 讀一行；輸入結束回傳 nullopt。
// 全螢幕時填滿整個視窗，prompt 固定在最後一列
std::optional<std::string> showPage(Io& io, const Block& content, const std::string& prompt);

}  // namespace ui

#endif
