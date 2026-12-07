#include "cart/screen.h"

#include <limits>
#include <map>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "account/account.h"
#include "cart/cart.h"
#include "common/input.h"
#include "menu/screen.h"
#include "ui/features.h"

namespace cart {

namespace {

struct CustomerCart {
    Cart cart;
    bool abandonedCouponAvailable = false;
};

std::map<std::string, CustomerCart>& customerCarts() {
    static std::map<std::string, CustomerCart> carts;
    return carts;
}

CustomerCart* currentCart() {
    const common::User* user = account::currentUser();
    if (user == nullptr) {
        return nullptr;
    }
    return &customerCarts()[user->studentId];
}

std::optional<int> readInt(ui::Io& io, const std::string& prompt, int minimum, int maximum) {
    while (true) {
        const auto line = ui::readLine(io, prompt);
        if (!line) {
            return std::nullopt;
        }
        const auto value = common::parseInt(*line);
        if (value && *value >= minimum && *value <= maximum) {
            return value;
        }
        io.out << ui::t("請輸入 ", "Enter a number from ") << minimum << ui::t(" 到 ", " to ") << maximum
               << "。\n";
    }
}

int availableStock(int itemId) {
    const common::MenuItem* item = menu::catalog().findItem(itemId);
    return item == nullptr ? 0 : item->stock;
}

std::vector<DeliveryCharge> deliveryCharges(const std::vector<CartLine>& items) {
    std::map<int, const common::Store*> stores;
    for (const CartLine& line : items) {
        stores[line.storeId] = menu::catalog().findStore(line.storeId);
    }

    std::vector<DeliveryCharge> charges;
    for (const auto& [storeId, store] : stores) {
        if (store == nullptr) {
            continue;
        }
        const int fee = store->area == "溫州街" || store->area == "公館" ? 15 : 25;
        charges.push_back({storeId, fee});
    }
    return charges;
}

std::vector<Promotion> availablePromotions(const CustomerCart& customerCart) {
    std::vector<Promotion> promotions = {FreeShippingPromotion{"滿 $179 免運"}};
    if (customerCart.abandonedCouponAvailable) {
        promotions.push_back(OrderPercentPromotion{"棄單 8 折券", 20});
    }
    return promotions;
}

std::string pricingErrorMessage(PricingError error) {
    switch (error) {
        case PricingError::None: return "";
        case PricingError::EmptyCart: return ui::t("購物車是空的。", "The cart is empty.");
        case PricingError::InvalidCartLine: return ui::t("購物車餐點資料無效。", "A cart item is invalid.");
        case PricingError::DuplicateItem: return ui::t("購物車有重複餐點資料。", "Duplicate cart items were found.");
        case PricingError::InvalidDeliveryCharge:
            return ui::t("店家運費資料無效。", "A delivery charge is invalid.");
        case PricingError::MissingDeliveryCharge:
            return ui::t("有店家缺少運費資料。", "A store is missing a delivery charge.");
        case PricingError::UnexpectedDeliveryCharge:
            return ui::t("運費資料包含購物車以外的店家。", "A delivery charge has no matching store.");
        case PricingError::InvalidPromotion:
            return ui::t("優惠規則無效，無法計算。", "A promotion rule is invalid.");
        case PricingError::AmountOverflow:
            return ui::t("金額超出可計算範圍，請減少數量。", "The amount exceeds the supported range.");
    }
    return ui::t("無法計算結帳金額。", "Unable to calculate the checkout amount.");
}

std::string money(int amount) { return "$" + std::to_string(amount); }

ui::Block renderCart(CustomerCart& customerCart, ui::Hotkeys& keys, const std::string& notice) {
    ui::Block content;
    if (!notice.empty()) {
        content.push_back(ui::paint(notice, ui::color::GRAY));
        content.push_back("");
    }
    if (customerCart.cart.empty()) {
        content.push_back(ui::t("購物車目前是空的，請先從菜單選餐。", "Your cart is empty. Choose items from a menu."));
    } else {
        for (const CartLine& line : customerCart.cart.items()) {
            const std::string changeKey = keys.add([&customerCart, itemId = line.itemId](ui::Io& io) {
                const int stock = availableStock(itemId);
                if (stock == 0) {
                    io.out << ui::paint(ui::t("餐點已售完，請移除後再選其他餐點。",
                                              "This item is sold out. Remove it and choose another item."),
                                        ui::color::RED)
                           << '\n';
                    ui::waitEnter(io);
                    return;
                }
                const int maximum = stock < 0 ? std::numeric_limits<int>::max() : stock;
                const auto quantity = readInt(
                    io, ui::t("輸入新的份數 > ", "Enter the new quantity > "), 1, maximum);
                if (!quantity) {
                    return;
                }
                const CartChangeResult result = customerCart.cart.setQuantity(itemId, *quantity, stock);
                if (result != CartChangeResult::Ok) {
                    io.out << ui::paint(ui::t("份數超出目前庫存或餐點已售完。", "Quantity exceeds stock or item is sold out."),
                                        ui::color::RED)
                           << '\n';
                    ui::waitEnter(io);
                }
            });
            const std::string removeKey = keys.add([&customerCart, itemId = line.itemId](ui::Io&) {
                customerCart.cart.removeItem(itemId);
            });
            content.push_back(changeKey + " " + line.storeName + "｜" + line.itemName + " ×" +
                              std::to_string(line.quantity) + "  " + money(line.unitPrice) + "／份  " +
                              removeKey + " " + ui::t("移除", "Remove"));
        }
        content.push_back("");
        const auto result =
            findBestPrice(customerCart.cart.items(), deliveryCharges(customerCart.cart.items()),
                          availablePromotions(customerCart));
        if (result.quote) {
            content.push_back(ui::t("餐點小計：", "Items: ") + money(result.quote->itemSubtotal));
        } else {
            content.push_back(ui::paint(pricingErrorMessage(result.error), ui::color::RED));
        }
    }

    content.push_back("");
    content.push_back(keys.add(ui::opener(ui::Feature::Menu)) + " " + ui::t("繼續選餐", "Browse menus"));
    if (!customerCart.cart.empty()) {
        content.push_back(keys.add(ui::opener(ui::Feature::PlaceOrder)) + " " +
                          ui::t("查看結帳明細", "View checkout"));
        content.push_back(keys.add([&customerCart](ui::Io& io) {
                              const auto confirmed =
                                  readInt(io, ui::t("清空購物車？（1 確認，0 取消）> ",
                                                   "Clear the cart? (1 yes, 0 no) > "),
                                          0, 1);
                              if (confirmed && *confirmed == 1) {
                                  customerCart.cart.clear();
                                  customerCart.abandonedCouponAvailable = false;
                              }
                          }) +
                          " " + ui::t("清空購物車", "Clear cart"));
    }
    return ui::box(content, 78, ui::color::LINE, ui::t("🛒 購物車", "🛒 Cart"));
}

ui::Block renderCheckout(const CustomerCart& customerCart, ui::Hotkeys& keys, const std::string& notice) {
    ui::Block content;
    if (!notice.empty()) {
        content.push_back(ui::paint(notice, ui::color::GRAY));
        content.push_back("");
    }

    const auto charges = deliveryCharges(customerCart.cart.items());
    const auto result = findBestPrice(customerCart.cart.items(), charges, availablePromotions(customerCart));
    if (!result.quote) {
        content.push_back(ui::paint(pricingErrorMessage(result.error), ui::color::RED));
        return ui::box(content, 72, ui::color::LINE, ui::t("結帳明細", "Checkout"));
    }

    const CheckoutQuote& quote = *result.quote;
    for (const StoreQuote& store : quote.stores) {
        content.push_back(ui::paint(store.storeName, ui::color::BOLD) + "  " +
                          ui::t("餐點小計 ", "Items ") + money(store.itemSubtotal) + "  " +
                          ui::t("運費 ", "Delivery ") + money(store.deliveryFee) +
                          (store.deliveryPayable < store.deliveryFee
                               ? ui::paint(" → " + money(store.deliveryPayable) + ui::t("（免運）", " (free)"),
                                           ui::color::GREEN)
                               : ""));
    }
    content.push_back("");
    content.push_back(ui::t("原價（餐點＋運費）：", "Original (items + delivery): ") +
                      money(quote.originalTotal));
    content.push_back(ui::t("套用優惠：", "Promotion: ") +
                      (quote.promotionName.empty() ? ui::t("無", "None") : quote.promotionName));
    content.push_back(ui::t("折抵金額：", "Discount: ") + money(quote.totalDiscount));
    content.push_back(ui::paint(ui::t("折後應付：", "Amount due: ") + money(quote.amountDue),
                                ui::color::BOLD));
    if (customerCart.abandonedCouponAvailable && quote.promotionName != "棄單 8 折券") {
        content.push_back(ui::paint(ui::t("棄單券已領取；系統只套用最低價的一種優惠。",
                                          "The abandonment coupon is available; only the lowest single offer is applied."),
                                    ui::color::GRAY));
    }
    content.push_back("");
    content.push_back(keys.add(ui::opener(ui::Feature::Cart)) + " " + ui::t("返回購物車", "Back to cart"));
    return ui::box(content, 72, ui::color::LINE, ui::t("🧾 結帳明細", "🧾 Checkout"));
}

void runCartScreen(ui::Io& io, CustomerCart& customerCart) {
    std::string notice;
    ui::runScreen(io, [&](ui::Hotkeys& keys) {
        return renderCart(customerCart, keys, notice);
    });
}

void showRetentionPrompt(ui::Io& io, CustomerCart& customerCart) {
    io.out << ui::paint(ui::t("要離開結帳嗎？領取棄單 8 折券後可繼續結帳或稍後使用。",
                              "Leaving checkout? Get a 20% abandonment coupon to continue or use later."),
                        ui::color::YELLOW)
           << '\n';
    const auto choice =
        readInt(io, ui::t("1 領券並繼續結帳、2 領券並離開、0 不領券離開 > ",
                         "1 Get coupon and continue, 2 get coupon and leave, 0 leave without coupon > "),
                0, 2);
    if (!choice || *choice == 0) {
        return;
    }
    customerCart.abandonedCouponAvailable = true;
    if (*choice == 1) {
        io.out << ui::paint(ui::t("已領取；系統會重新比較所有單一優惠並採用最低價。",
                                  "Coupon received; the optimizer will compare each single offer."),
                            ui::color::GREEN)
               << '\n';
        ui::waitEnter(io);
    }
}

void runCheckoutScreen(ui::Io& io, CustomerCart& customerCart) {
    if (customerCart.cart.empty()) {
        ui::runScreen(io, [](ui::Hotkeys&) {
            return ui::box({ui::t("購物車目前是空的，請先從菜單選餐。", "Your cart is empty. Choose items from a menu.")},
                           64, ui::color::LINE, ui::t("結帳明細", "Checkout"));
        });
        return;
    }

    std::string notice;
    while (true) {
        ui::Hotkeys keys;
        const ui::Block screen = renderCheckout(customerCart, keys, notice);
        notice.clear();
        ui::clearScreen(io.out);
        for (const auto& line : screen) {
            io.out << line << "\x1b[K\n";
        }
        io.out << '\n' << ui::paint("0", ui::color::KEY) << ' '
               << ui::t("返回／離開（可領棄單優惠）", "Back / leave (abandonment coupon available)") << "   "
               << ui::paint("L", ui::color::KEY) << ' ' << ui::t("English", "中文") << '\n';

        const auto line = ui::readLine(io, ui::t("輸入號碼後按 Enter > ", "Enter a number > "));
        if (!line) {
            return;
        }
        const auto choice = common::parseInt(*line);
        if (choice && *choice == 0) {
            if (!customerCart.abandonedCouponAvailable) {
                showRetentionPrompt(io, customerCart);
                if (customerCart.abandonedCouponAvailable) {
                    notice = ui::t("棄單 8 折券已加入可用優惠。", "The 20% abandonment coupon is now available.");
                    continue;
                }
            }
            return;
        }
        const auto letter = line->find_first_not_of(" \t");
        if (letter != std::string::npos && (line->at(letter) == 'L' || line->at(letter) == 'l')) {
            ui::setLang(ui::lang() == ui::Lang::Zh ? ui::Lang::En : ui::Lang::Zh);
            continue;
        }
        if (!choice || !keys.press(io, *choice)) {
            notice = ui::t("畫面上沒有這個號碼，請再試一次。", "That number isn't on screen. Please try again.");
        }
    }
}

void addSelectedMenuItem(ui::Io& io, CustomerCart& customerCart, const std::string& selection) {
    const common::Store* store = nullptr;
    std::size_t storePrefixSize = 0;
    for (const common::Store& candidate : menu::catalog().stores()) {
        const std::string prefix = candidate.name + "｜";
        if (selection.rfind(prefix, 0) == 0 && prefix.size() > storePrefixSize) {
            store = &candidate;
            storePrefixSize = prefix.size();
        }
    }
    if (store == nullptr) {
        runCartScreen(io, customerCart);
        return;
    }
    const std::string itemName = selection.substr(storePrefixSize);
    for (const common::MenuItem& item : store->items) {
        if (item.name != itemName) {
            continue;
        }
        const CartLine line{store->id, store->name, item.id, item.name, item.price, 1};
        const CartChangeResult result = customerCart.cart.addItem(line, item.stock);
        std::string notice;
        switch (result) {
            case CartChangeResult::Ok: notice = ui::t("已加入購物車。", "Added to cart."); break;
            case CartChangeResult::SoldOut: notice = ui::t("這道餐點已售完。", "This item is sold out."); break;
            case CartChangeResult::InsufficientStock:
                notice = ui::t("份數已達目前庫存。", "The cart quantity has reached available stock.");
                break;
            case CartChangeResult::QuantityOverflow:
                notice = ui::t("餐點數量超出可計算範圍。", "The item quantity exceeds the supported range.");
                break;
            case CartChangeResult::InvalidItem:
            case CartChangeResult::ItemNotFound:
                notice = ui::t("餐點資料無效，無法加入。", "Invalid item; unable to add it.");
                break;
        }
        ui::runScreen(io, [&customerCart, &notice](ui::Hotkeys& keys) {
            return renderCart(customerCart, keys, notice);
        });
        return;
    }
    runCartScreen(io, customerCart);
}

void openCartFeature(ui::Io& io) {
    CustomerCart* customerCart = currentCart();
    if (customerCart == nullptr) {
        io.out << ui::paint(ui::t("請先登入顧客帳號再使用購物車。", "Log in to use the cart."),
                            ui::color::RED)
               << '\n';
        ui::waitEnter(io);
        return;
    }
    addSelectedMenuItem(io, *customerCart, ui::selectedItem());
}

void openCheckoutFeature(ui::Io& io) {
    CustomerCart* customerCart = currentCart();
    if (customerCart == nullptr) {
        io.out << ui::paint(ui::t("請先登入顧客帳號再查看結帳明細。", "Log in to view checkout."),
                            ui::color::RED)
               << '\n';
        ui::waitEnter(io);
        return;
    }
    runCheckoutScreen(io, *customerCart);
}

void openAbandonedDeals(ui::Io& io) {
    openCheckoutFeature(io);
}

}  // namespace

void registerCartFeatures() {
    ui::registerFeature(ui::Feature::Cart, openCartFeature);
    ui::registerFeature(ui::Feature::Discount, openCheckoutFeature);
    ui::registerFeature(ui::Feature::PlaceOrder, openCheckoutFeature);
    ui::registerFeature(ui::Feature::AbandonedDeals, openAbandonedDeals);
}

}  // namespace cart
