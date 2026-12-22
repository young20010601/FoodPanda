#include "order_notes/screen.h"

#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "accept_orders/accept_orders.h"
#include "customer_orders/customer_orders.h"
#include "order_notes/order_notes.h"
#include "store_account/screen.h"
#include "ui/features.h"

namespace order_notes {

namespace {

const ui::PageTitle TITLE{"📝 訂單備註", "📝 Order notes"};

std::string statusText(customer_orders::OrderStatus status) {
    return status == customer_orders::OrderStatus::Delivering ? ui::t("外送中", "Delivering")
                                                              : ui::t("待接單", "Waiting");
}

}  // namespace

// 把備註切成每行不超過 width 個顯示寬度（中文字寬 2），框線不會被長備註撐破
ui::Block wrapNote(const std::string& text, std::size_t width) {
    ui::Block lines;
    std::string current;
    std::size_t i = 0;
    while (i < text.size()) {
        std::size_t len = 1;  // 這個 UTF-8 字元有幾個位元組
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        if (lead >= 0xF0) {
            len = 4;
        } else if (lead >= 0xE0) {
            len = 3;
        } else if (lead >= 0xC0) {
            len = 2;
        }
        const std::string ch = text.substr(i, len);
        if (!current.empty() && ui::displayWidth(current + ch) > width) {
            lines.push_back(current);
            current.clear();
        }
        current += ch;
        i += len;
    }
    if (!current.empty()) {
        lines.push_back(current);
    }
    return lines;
}

void runOrderNotesScreen(ui::Io& io, std::optional<int> storeId) {
    ui::runScreen(io, [storeId](ui::Hotkeys&) {
        const std::size_t width = ui::screenWidth();
        ui::Block content;
        if (!storeId) {
            content.push_back(ui::paint(ui::t("請先登入店家帳號。", "Please log in as a store first."), ui::color::RED));
            return ui::box(content, width, ui::color::LINE, ui::t(TITLE.zh, TITLE.en));
        }
        // 每次重畫都重讀：顧客視窗剛下的單、剛存的備註按 Enter 就出現；訂單讀失敗時沿用手上的資料
        std::string refreshError;
        customer_orders::orders().refresh(refreshError);
        std::string error;
        const std::optional<std::map<int, std::string>> notes = loadAll(error);
        if (!notes) {
            content.push_back(ui::paint(error, ui::color::RED));
            content.push_back(ui::paint(ui::t("資料檔沒有被改動，修好格式後按 Enter 重新整理。",
                                              "The data file was not changed. Fix it and press Enter to refresh."),
                                        ui::color::GRAY));
            return ui::box(content, width, ui::color::LINE, ui::t(TITLE.zh, TITLE.en));
        }
        const std::vector<NoteEntry> entries = activeNotes(customer_orders::orders(), *storeId, *notes);
        if (entries.empty()) {
            content.push_back(ui::paint(ui::t("目前沒有附備註的待處理訂單", "No active orders with notes"),
                                        ui::color::GRAY));
        }
        const std::size_t noteWidth = width > 16 ? width - 16 : 1;
        for (const NoteEntry& entry : entries) {
            if (&entry != &entries.front()) {
                content.push_back("");
            }
            content.push_back(ui::paint(ui::t("店家訂單 #", "Store order #") + std::to_string(entry.store->id), ui::color::BOLD) + "  " +
                              ui::paint(statusText(entry.store->status), ui::color::BLUE) + "  " +
                              entry.order->orderedAt + "  " + accept_orders::itemSummary(*entry.store));
            const ui::Block noteLines = wrapNote(entry.note, noteWidth);
            for (std::size_t i = 0; i < noteLines.size(); ++i) {
                content.push_back((i == 0 ? "    📝 " : "       ") + noteLines[i]);
            }
        }
        return ui::box(content, width, ui::color::LINE, ui::t(TITLE.zh, TITLE.en));
    });
}

void registerOrderNotesFeature() {
    std::string error;
    if (!ensureDataFile(error)) {
        std::cerr << error << '\n';  // 建不起來不影響其他功能，存備註時會再試一次
    }
    ui::registerFeature(ui::Feature::OrderNotes,
                        [](ui::Io& io) { runOrderNotesScreen(io, store_account::currentStoreId()); });
}

std::optional<std::string> askNote(ui::Io& io, const std::string& prompt) {
    while (true) {
        const std::optional<std::string> line = ui::readLine(io, prompt);
        if (!line) {
            return std::nullopt;  // 輸入結束：交給呼叫的人當作取消
        }
        std::string error;
        if (const std::optional<std::string> note = validate(*line, error)) {
            return note;  // 已去掉前後空白；空字串代表不寫備註
        }
        io.out << ui::paint(error + ui::t("，請重新輸入。", ". Please try again."), ui::color::RED) << '\n';
    }
}

}  // namespace order_notes
