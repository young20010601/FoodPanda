#include "customer_chat/screen.h"

#include <functional>
#include <iostream>
#include <string>
#include <vector>

#include "accept_orders/accept_orders.h"
#include "account/account.h"
#include "customer_chat/customer_chat.h"
#include "customer_orders/customer_orders.h"
#include "order_notes/order_notes.h"
#include "store_account/screen.h"
#include "ui/app.h"
#include "ui/features.h"

namespace customer_chat {

namespace {

const ui::PageTitle TITLE{"📩 顧客訊息", "📩 Messages"};
const ui::PageTitle BROADCAST_TITLE{"群發", "Broadcast"};

using SendText = std::function<void(ui::Io&, const std::string&)>;

std::string statusText(customer_orders::OrderStatus status) {
    switch (status) {
        case customer_orders::OrderStatus::Paid: return ui::t("待接單", "Waiting");
        case customer_orders::OrderStatus::Delivering: return ui::t("外送中", "Delivering");
        case customer_orders::OrderStatus::Completed: return ui::t("已完成", "Completed");
        case customer_orders::OrderStatus::Cancelled: return ui::t("已取消", "Cancelled");
    }
    return "";
}

std::string nicknameOf(const std::string& studentId) {
    const std::optional<common::User> user = account::findUser(account::DEFAULT_PATH, studentId);
    return user ? user->nickname : ui::t("顧客", "Customer");
}

// 每次重畫前重讀訂單：顧客視窗剛下的單、剛確認收餐，按 Enter 就看得到；讀失敗時沿用手上的資料
void refreshOrders() {
    std::string error;
    customer_orders::orders().refresh(error);
}

// 讀一則要送出的訊息：直接按 Enter 取消（回傳 nullopt），格式不對就說原因、請他重打
std::optional<std::string> readMessage(ui::Io& io) {
    while (true) {
        const std::optional<std::string> line = ui::readLine(
            io, ui::t("輸入訊息（最多 100 字，直接按 Enter 取消）> ", "Message (max 100 chars, Enter to cancel) > "));
        if (!line || line->find_first_not_of(" \t") == std::string::npos) {
            return std::nullopt;
        }
        std::string error;
        if (const std::optional<std::string> text = validate(*line, error)) {
            return text;
        }
        io.out << ui::paint(error + ui::t("，請重新輸入。", ". Please try again."), ui::color::RED) << '\n';
    }
}

// 「輸入訊息」和 3 個範本按鈕：選範本直接送出，選輸入就讀一行
void addComposeButtons(ui::Hotkeys& keys, ui::Block& content, const SendText& send) {
    content.push_back(keys.add([send](ui::Io& io) {
        if (const std::optional<std::string> text = readMessage(io)) {
            send(io, *text);
        }
    }) + " ✏️ " + ui::t("輸入訊息", "Type a message"));
    for (const std::string& text : templates()) {
        content.push_back(keys.add([send, text](ui::Io& io) { send(io, text); }) + " " +
                          ui::paint(ui::t("範本：", "Template: "), ui::color::GRAY) + text);
    }
}

void addNotice(ui::Block& content, const std::string& notice, bool ok) {
    if (!notice.empty()) {
        content.push_back(ui::paint(notice, ok ? ui::color::GREEN : ui::color::RED));
        content.push_back("");
    }
}

// 一筆訂單的聊天室
void runThreadScreen(ui::Io& io, int storeId, int storeOrderId) {
    std::string notice;
    bool noticeOk = true;
    const std::string id = ui::t("店家訂單 #", "Store order #") + std::to_string(storeOrderId);
    ui::runScreen(
        io,
        [&](ui::Hotkeys& keys) {
            const std::size_t width = ui::screenWidth();
            ui::Block content;
            addNotice(content, notice, noticeOk);
            refreshOrders();
            const customer_orders::OrderStore& orders = customer_orders::orders();
            const customer_orders::StoreOrder* store = orders.findStoreOrder(storeOrderId);
            if (store == nullptr || store->storeId != storeId) {
                content.push_back(ui::paint(ui::t("找不到這筆訂單。", "Order not found."), ui::color::RED));
                return ui::box(content, width, ui::color::LINE, id);
            }
            std::string error;
            const std::optional<std::vector<Message>> messages = loadAll(error);
            if (!messages) {
                content.push_back(ui::paint(error, ui::color::RED));
                content.push_back(ui::paint(ui::t("資料檔沒有被改動，修好格式後按 Enter 重新整理。",
                                                  "The data file was not changed. Fix it and press Enter to refresh."),
                                            ui::color::GRAY));
                return ui::box(content, width, ui::color::LINE, id);
            }
            for (const customer_orders::OrderRecord* order : orders.ofStore(storeId)) {
                for (const customer_orders::StoreOrder& s : order->stores) {
                    if (s.id == storeOrderId) {
                        content.push_back(ui::paint(id, ui::color::BOLD) + "  " +
                                          ui::paint(statusText(s.status), ui::color::BLUE) + "  " +
                                          nicknameOf(order->studentId) + "  " + order->orderedAt);
                    }
                }
            }
            const std::string note = order_notes::noteOf(storeOrderId);
            content.push_back(ui::t("餐點：", "Items: ") + accept_orders::itemSummary(*store));
            content.push_back(ui::t("備註：", "Note: ") + (note.empty() ? ui::t("（無備註）", "(none)") : note));
            content.push_back(ui::paint(ui::rule(width - 4), ui::color::LINE));

            const ui::Block lines = threadLines(*messages, storeOrderId, Sender::Store, width - 4);
            if (lines.empty()) {
                content.push_back(ui::paint(ui::t("還沒有訊息", "No messages yet"), ui::color::GRAY));
            }
            content.insert(content.end(), lines.begin(), lines.end());
            // 畫出來之後才把顧客的訊息標成已讀：這次畫面上還看得到「●」
            for (const Message& m : *messages) {
                if (m.storeOrderId == storeOrderId && m.sender == Sender::Customer && !m.readByOther) {
                    std::string markError;
                    markReadByStore(orders, storeOrderId, storeId, markError);
                    break;
                }
            }
            content.push_back(ui::paint(ui::rule(width - 4), ui::color::LINE));
            if (canSend(*store)) {
                addComposeButtons(keys, content, [&, storeId, storeOrderId](ui::Io&, const std::string& text) {
                    refreshOrders();
                    std::string sendError;
                    noticeOk = sendFromStore(customer_orders::orders(), storeOrderId, storeId, text, sendError);
                    notice = noticeOk ? ui::t("已送出，顧客會收到 🔔 通知。", "Sent. The customer gets a 🔔 notice.")
                                      : sendError;
                });
            } else {
                content.push_back(ui::paint(ui::t("這筆訂單已完成，只能看紀錄。", "This order is completed (read only)."),
                                            ui::color::GRAY));
            }
            return ui::box(content, width, ui::color::LINE, id);
        },
        {id, id});
}

// 群發給這家店所有待接單、外送中的訂單
void runBroadcastScreen(ui::Io& io, int storeId) {
    std::string notice;
    bool noticeOk = true;
    ui::runScreen(
        io,
        [&](ui::Hotkeys& keys) {
            const std::size_t width = ui::screenWidth();
            ui::Block content;
            addNotice(content, notice, noticeOk);
            refreshOrders();
            const int count = activeOrderCount(customer_orders::orders(), storeId);
            if (count == 0) {
                content.push_back(ui::paint(ui::t("目前沒有進行中的訂單", "No active orders"), ui::color::GRAY));
                return ui::box(content, width, ui::color::LINE, ui::t(BROADCAST_TITLE.zh, BROADCAST_TITLE.en));
            }
            content.push_back(ui::t("會傳給 ", "Sends to ") + ui::paint(std::to_string(count), ui::color::BOLD) +
                              ui::t(" 筆進行中的訂單（待接單、外送中），每位顧客都會收到 🔔 通知",
                                    " active orders; every customer gets a 🔔 notice"));
            content.push_back("");
            addComposeButtons(keys, content, [&, storeId](ui::Io& in, const std::string& text) {
                refreshOrders();
                const int targets = activeOrderCount(customer_orders::orders(), storeId);
                const std::optional<int> confirm = ui::readInt(
                    in,
                    ui::t("將傳給 ", "Send to ") + std::to_string(targets) +
                        ui::t(" 筆訂單，確定嗎？1 確定 0 取消 > ", " orders? 1 yes 0 cancel > "),
                    0, 1);
                if (!confirm || *confirm == 0) {
                    noticeOk = true;
                    notice = ui::t("已取消群發。", "Broadcast cancelled.");
                    return;
                }
                std::string error;
                refreshOrders();
                const std::optional<int> sent = broadcast(customer_orders::orders(), storeId, text, error);
                noticeOk = sent.has_value();
                notice = sent ? ui::t("已群發給 ", "Sent to ") + std::to_string(*sent) + ui::t(" 筆訂單。", " orders.")
                              : error;
            });
            return ui::box(content, width, ui::color::LINE, ui::t(BROADCAST_TITLE.zh, BROADCAST_TITLE.en));
        },
        BROADCAST_TITLE);
}

// ── 前台（顧客）──

const ui::PageTitle CUSTOMER_TITLE{"📩 店家訊息", "📩 Messages"};

// 顧客那一端的一筆訂單聊天室：上面是店名、狀態、餐點、自己寫的備註，下面是訊息（自己的靠右、店家的靠左）
void runCustomerThreadScreen(ui::Io& io, const std::string& studentId, int storeOrderId) {
    std::string notice;
    bool noticeOk = true;
    const std::string id = ui::t("店家訂單 #", "Store order #") + std::to_string(storeOrderId);
    ui::runScreen(
        io,
        [&](ui::Hotkeys& keys) {
            const std::size_t width = ui::screenWidth();
            ui::Block content;
            addNotice(content, notice, noticeOk);
            refreshOrders();  // 店家剛接單（變外送中）、訂單已完成，按 Enter 就看得到
            const customer_orders::OrderStore& orders = customer_orders::orders();
            // 每次重畫都用編號重找，不留上一次畫面的指標；不是自己的訂單當作找不到
            const customer_orders::OrderRecord* order = nullptr;
            const customer_orders::StoreOrder* store = nullptr;
            for (const customer_orders::OrderRecord* o : orders.of(studentId)) {
                for (const customer_orders::StoreOrder& s : o->stores) {
                    if (s.id == storeOrderId) {
                        order = o;
                        store = &s;
                    }
                }
            }
            if (store == nullptr) {
                content.push_back(ui::paint(ui::t("找不到這筆訂單。", "Order not found."), ui::color::RED));
                return ui::box(content, width, ui::color::LINE, id);
            }
            std::string error;
            const std::optional<std::vector<Message>> messages = loadAll(error);
            if (!messages) {
                content.push_back(ui::paint(error, ui::color::RED));
                content.push_back(ui::paint(ui::t("資料檔沒有被改動，請通知店家或稍後再按 Enter 重新整理。",
                                                  "The data file was not changed. Press Enter to refresh later."),
                                            ui::color::GRAY));
                return ui::box(content, width, ui::color::LINE, id);
            }
            content.push_back(ui::paint(store->storeName, ui::color::BOLD) + "  " + ui::paint(id, ui::color::GRAY) +
                              "  " + ui::paint(statusText(store->status), ui::color::BLUE) + "  " + order->orderedAt);
            const std::string note = order_notes::noteOf(storeOrderId);
            content.push_back(ui::t("餐點：", "Items: ") + accept_orders::itemSummary(*store));
            content.push_back(ui::t("我的備註：", "My note: ") + (note.empty() ? ui::t("（無備註）", "(none)") : note));
            content.push_back(ui::paint(ui::rule(width - 4), ui::color::LINE));

            const ui::Block lines = threadLines(*messages, storeOrderId, Sender::Customer, width - 4);
            if (lines.empty()) {
                content.push_back(ui::paint(ui::t("還沒有訊息，可以先問店家問題", "No messages yet. Ask the store anything."),
                                            ui::color::GRAY));
            }
            content.insert(content.end(), lines.begin(), lines.end());
            // 畫出來之後才把店家的訊息標成已讀：這次畫面上還看得到「●」
            for (const Message& m : *messages) {
                if (m.storeOrderId == storeOrderId && m.sender == Sender::Store && !m.readByOther) {
                    std::string markError;
                    markReadByCustomer(orders, storeOrderId, studentId, markError);
                    break;
                }
            }
            content.push_back(ui::paint(ui::rule(width - 4), ui::color::LINE));
            if (canSend(*store)) {
                // 顧客沒有範本，只有自己打字；訂單歸屬、能不能傳、字數都由 sendFromCustomer 檢查
                content.push_back(keys.add([&, storeOrderId](ui::Io& in) {
                    const std::optional<std::string> text = readMessage(in);
                    if (!text) {
                        return;
                    }
                    refreshOrders();
                    std::string sendError;
                    noticeOk = sendFromCustomer(customer_orders::orders(), storeOrderId, studentId, *text, sendError);
                    notice = noticeOk ? ui::t("已送出，店家在後台「📩 顧客訊息」看得到。",
                                              "Sent. The store sees it in its Messages.")
                                      : sendError;
                }) + " ✏️ " + ui::t("輸入訊息", "Type a message"));
            } else {
                content.push_back(ui::paint(ui::t("這筆訂單已完成，只能看紀錄。", "This order is completed (read only)."),
                                            ui::color::GRAY));
            }
            return ui::box(content, width, ui::color::LINE, id);
        },
        {id, id});
}

}  // namespace

void runStoreMessagesScreen(ui::Io& io, const std::string& studentId) {
    ui::runScreen(io, [&studentId](ui::Hotkeys& keys) {
        const std::size_t width = ui::screenWidth();
        ui::Block content;
        if (studentId.empty()) {
            content.push_back(ui::paint(ui::t("請先登入顧客帳號。", "Log in to your customer account first."),
                                        ui::color::RED));
            return ui::box(content, width, ui::color::LINE, ui::t(CUSTOMER_TITLE.zh, CUSTOMER_TITLE.en));
        }
        refreshOrders();  // 看得到剛下的單、店家剛接的單
        std::string error;
        const std::optional<std::vector<Message>> messages = loadAll(error);
        if (!messages) {
            content.push_back(ui::paint(error, ui::color::RED));
            content.push_back(ui::paint(ui::t("資料檔沒有被改動，請稍後再按 Enter 重新整理。",
                                              "The data file was not changed. Press Enter to refresh later."),
                                        ui::color::GRAY));
            return ui::box(content, width, ui::color::LINE, ui::t(CUSTOMER_TITLE.zh, CUSTOMER_TITLE.en));
        }
        content.push_back(ui::paint(ui::t("每筆訂單一個聊天室：待接單、外送中可以傳訊息，已完成只能看紀錄",
                                          "One chat per order: send while waiting or delivering; completed is read only"),
                                    ui::color::GRAY));
        content.push_back(ui::paint(ui::rule(width - 4), ui::color::LINE));
        const std::vector<Thread> threads = threadsOfCustomer(customer_orders::orders(), studentId, *messages);
        if (threads.empty()) {
            content.push_back(ui::paint(ui::t("目前沒有進行中或有訊息的訂單", "No active orders or messages"),
                                        ui::color::GRAY));
        }
        for (const Thread& thread : threads) {
            const int storeOrderId = thread.store->id;  // 按鈕只存編號：orders 重新讀檔後指標就不能用
            std::string row = keys.add(
                [&studentId, storeOrderId](ui::Io& in) { runCustomerThreadScreen(in, studentId, storeOrderId); });
            row += thread.unread > 0 ? " " + ui::paint("●", ui::color::RED) + " " : "   ";
            row += ui::paint(thread.store->storeName, ui::color::BOLD) + "  " +
                   ui::paint(ui::t("店家訂單 #", "Store order #") + std::to_string(storeOrderId), ui::color::GRAY) + "  " +
                   ui::paint(statusText(thread.store->status), ui::color::BLUE) + "  ";
            if (thread.unread > 0) {
                row += ui::paint(ui::t("未讀 ", "Unread ") + std::to_string(thread.unread), ui::color::RED);
            } else if (thread.last) {
                const std::string who =
                    thread.last->sender == Sender::Store ? ui::t("店家：", "Store: ") : ui::t("我：", "Me: ");
                row += ui::paint("「" + who + thread.last->text + "」", ui::color::GRAY);
            } else {
                row += accept_orders::itemSummary(*thread.store);
            }
            content.push_back(ui::fitColored(row, width - 4));
        }
        return ui::box(content, width, ui::color::LINE, ui::t(CUSTOMER_TITLE.zh, CUSTOMER_TITLE.en));
    });
}

void runCustomerChatScreen(ui::Io& io, std::optional<int> storeId) {
    ui::runScreen(io, [storeId](ui::Hotkeys& keys) {
        const std::size_t width = ui::screenWidth();
        ui::Block content;
        if (!storeId) {
            content.push_back(ui::paint(ui::t("請先登入店家帳號。", "Please log in as a store first."), ui::color::RED));
            return ui::box(content, width, ui::color::LINE, ui::t(TITLE.zh, TITLE.en));
        }
        refreshOrders();
        std::string error;
        const std::optional<std::vector<Message>> messages = loadAll(error);
        if (!messages) {
            content.push_back(ui::paint(error, ui::color::RED));
            content.push_back(ui::paint(ui::t("資料檔沒有被改動，修好格式後按 Enter 重新整理。",
                                              "The data file was not changed. Fix it and press Enter to refresh."),
                                        ui::color::GRAY));
            return ui::box(content, width, ui::color::LINE, ui::t(TITLE.zh, TITLE.en));
        }
        const int id = *storeId;
        content.push_back(keys.add([id](ui::Io& in) { runBroadcastScreen(in, id); }) + " 📣 " +
                          ui::t("群發給所有進行中訂單（例如今日休息）", "Broadcast to all active orders"));
        content.push_back(ui::paint(ui::rule(width - 4), ui::color::LINE));
        const std::vector<Thread> threads = threadsOfStore(customer_orders::orders(), id, *messages);
        if (threads.empty()) {
            content.push_back(ui::paint(ui::t("目前沒有進行中或有訊息的訂單", "No active orders or messages"),
                                        ui::color::GRAY));
        }
        for (const Thread& thread : threads) {
            const int storeOrderId = thread.store->id;
            std::string row = keys.add([id, storeOrderId](ui::Io& in) { runThreadScreen(in, id, storeOrderId); });
            row += thread.unread > 0 ? " " + ui::paint("●", ui::color::RED) + " " : "   ";
            row += ui::paint(ui::t("店家訂單 #", "Store order #") + std::to_string(storeOrderId), ui::color::BOLD) + "  " +
                   ui::paint(statusText(thread.store->status), ui::color::BLUE) + "  " +
                   nicknameOf(thread.order->studentId) + "  " + accept_orders::itemSummary(*thread.store) + "  ";
            if (thread.unread > 0) {
                row += ui::paint(ui::t("未讀 ", "Unread ") + std::to_string(thread.unread), ui::color::RED);
            } else if (thread.last) {
                const std::string who =
                    thread.last->sender == Sender::Store ? ui::t("店家：", "Store: ") : ui::t("顧客：", "Customer: ");
                row += ui::paint("「" + who + thread.last->text + "」", ui::color::GRAY);
            }
            content.push_back(ui::fitColored(row, width - 4));
        }
        return ui::box(content, width, ui::color::LINE, ui::t(TITLE.zh, TITLE.en));
    });
}

void registerCustomerChatFeature() {
    std::string error;
    if (!ensureDataFile(error)) {
        std::cerr << error << '\n';  // 建不起來不影響其他功能，傳訊息時會再試一次
    }
    ui::registerFeature(ui::Feature::CustomerChat,
                        [](ui::Io& io) { runCustomerChatScreen(io, store_account::currentStoreId()); });
    ui::setUnreadMessageCounter([] {
        const std::optional<int> storeId = store_account::currentStoreId();
        return storeId ? unreadForStore(customer_orders::orders(), *storeId) : 0;
    });
    // 前台：首頁「📩 店家訊息」和它旁邊的未讀數
    ui::registerFeature(ui::Feature::StoreChat, [](ui::Io& io) {
        const common::User* user = account::currentUser();
        runStoreMessagesScreen(io, user != nullptr ? user->studentId : "");
    });
    ui::setCustomerUnreadMessageCounter([] {
        const common::User* user = account::currentUser();
        return user != nullptr ? unreadForCustomer(customer_orders::orders(), user->studentId) : 0;
    });
}

}  // namespace customer_chat
