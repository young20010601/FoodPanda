#include "cart/cart.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <regex>
#include <sstream>
#include <streambuf>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "account/account.h"
#include "cart/screen.h"
#include "common/safe_file.h"
#include "complaint/complaint.h"
#include "complaint/screen.h"
#include "customer_orders/customer_orders.h"
#include "customer_orders/screen.h"
#include "menu/screen.h"
#include "order_notes/order_notes.h"
#include "partners/partners.h"
#include "payment/screen.h"
#include "ranking/ranking.h"
#include "schedule/schedule.h"
#include "ui/app.h"
#include "ui/features.h"
#include "ui/widgets.h"

namespace {

cart::CartLine burger(int quantity, int price = 100) {
    return {1, "測試便當店", 101, "招牌便當", price, quantity};
}

TEST(CartPricingTest, DoesNotDiscountAnAbandonedMealOfferAgain) {
    cart::CartLine regularLine = burger(1);
    cart::CartLine abandonedLine = burger(1, 80);
    abandonedLine.abandonedMealId = 1;
    const auto result =
        cart::findBestPrice({regularLine, abandonedLine}, {{1, 20}},
                            {cart::OrderPercentPromotion{"整筆 8 折優惠", 20}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->itemSubtotal, 180);
    EXPECT_EQ(result.quote->itemDiscount, 20);
    EXPECT_EQ(result.quote->amountDue, 180);
}

cart::CartLine tea(int quantity, int price = 50) {
    return {2, "測試飲料店", 201, "紅茶", price, quantity};
}

namespace {

// 棄單畫面測試共用：暫存資料夾、菜單、購物車、訂單、客訴都指到暫存檔
struct AbandonedScreenFixture {
    std::filesystem::path dir;
    explicit AbandonedScreenFixture(const std::string& name)
        : dir(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(dir);
        ui::setLang(ui::Lang::Zh);
        menu::registerMenuFeature(dir / "stores.txt");
        cart::registerCartFeatures(dir / "cart_data.txt", dir / "group_orders.txt", dir / "abandoned_meals.txt");
        customer_orders::registerCustomerOrdersFeature(dir / "customer_orders.txt");
        complaint::registerComplaintFeature(dir / "complaints.txt");
    }
    ~AbandonedScreenFixture() {
        account::logout();
        std::filesystem::remove_all(dir);
        ui::setLang(ui::Lang::Zh);
    }
};

// 幫 studentId 下一筆單：第一家店的第一個餐點 quantity 份，回傳逐店訂單編號；accepted 時店家已接單
int placeOrder(const std::string& studentId, const std::string& orderedAt, int quantity, bool accepted) {
    const common::Store& store = menu::catalog().stores().front();
    const common::MenuItem& item = store.items.front();
    customer_orders::OrderRecord order;
    order.studentId = studentId;
    order.orderedAt = orderedAt;
    order.itemSubtotal = item.price * quantity;
    order.totalPaid = item.price * quantity;
    customer_orders::StoreOrder storeOrder;
    storeOrder.storeId = store.id;
    storeOrder.storeName = store.name;
    storeOrder.itemSubtotal = item.price * quantity;
    storeOrder.totalPaid = item.price * quantity;
    storeOrder.items.push_back({item.id, item.name, item.price, quantity});
    order.stores.push_back(storeOrder);
    std::string error;
    const auto id = customer_orders::orders().add(order, error);
    EXPECT_TRUE(id.has_value()) << error;
    const int storeOrderId = customer_orders::orders().find(*id)->stores.front().id;
    if (accepted) {
        EXPECT_TRUE(customer_orders::orders().markDelivering(storeOrderId, store.id, error)) << error;
    }
    return storeOrderId;
}

std::string runAbandonedScreen(const std::string& input) {
    std::istringstream in(input);
    std::ostringstream out;
    ui::Io io{in, out};
    ui::openFeature(io, ui::Feature::AbandonedDeals);
    return out.str();
}

std::string today() { return schedule::formatTime(schedule::nowTaipei()); }

}  // namespace
TEST(CartScreenTest, PublishesAndPurchasesPreparedMealAtEightyPercent) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_abandoned_meal_screen_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            std::filesystem::remove_all(path);
            ui::setLang(ui::Lang::Zh);
        }
    } cleanup{dir};

    ui::setLang(ui::Lang::Zh);
    menu::registerMenuFeature(dir / "stores.txt");
    const std::filesystem::path cartPath = dir / "cart_data.txt";
    const std::filesystem::path groupPath = dir / "group_orders.txt";
    const std::filesystem::path offersPath = dir / "abandoned_meals.txt";
    cart::registerCartFeatures(cartPath, groupPath, offersPath);
    customer_orders::registerCustomerOrdersFeature(dir / "customer_orders.txt");
    complaint::registerComplaintFeature(dir / "complaints.txt");
    ASSERT_FALSE(menu::catalog().stores().empty());
    const common::Store& selectedStore = menu::catalog().stores().front();
    ASSERT_FALSE(selectedStore.items.empty());
    const common::MenuItem& selectedItem = selectedStore.items.front();

    // 甲今天訂了這份餐點、店家已接單，才能刊登成棄單（刊登、選餐點、確認）
    account::setCurrentUser({"B12902001", "顧客甲", "資工系"});
    placeOrder("B12902001", today(), 1, true);
    std::istringstream sellerInput("1\n1\n1\n0\n");
    std::ostringstream sellerOutput;
    ui::Io sellerIo{sellerInput, sellerOutput};
    ui::openFeature(sellerIo, ui::Feature::AbandonedDeals);
    EXPECT_NE(sellerOutput.str().find("餐點已刊登"), std::string::npos);

    account::setCurrentUser({"B12902002", "顧客乙", "資工系"});
    std::istringstream buyerInput("1\n1\n0\n");
    std::ostringstream buyerOutput;
    ui::Io buyerIo{buyerInput, buyerOutput};
    ui::openFeature(buyerIo, ui::Feature::AbandonedDeals);
    EXPECT_NE(buyerOutput.str().find("加入購物車並保留"), std::string::npos);
    EXPECT_NE(buyerOutput.str().find("$" + std::to_string(cart::abandonedMealPrice(selectedItem.price))),
              std::string::npos);

    std::istringstream cartInput("0\n");
    std::ostringstream cartOutput;
    ui::Io cartIo{cartInput, cartOutput};
    ui::openFeature(cartIo, ui::Feature::Cart);
    EXPECT_NE(cartOutput.str().find("棄單餐點 8 折"), std::string::npos);
    EXPECT_NE(cartOutput.str().find("$" + std::to_string(cart::abandonedMealPrice(selectedItem.price))),
              std::string::npos);

    cart::registerCartFeatures(cartPath, groupPath, offersPath);
    std::istringstream reloadInput("0\n");
    std::ostringstream reloadOutput;
    ui::Io reloadIo{reloadInput, reloadOutput};
    ui::openFeature(reloadIo, ui::Feature::Cart);
    EXPECT_NE(reloadOutput.str().find("棄單餐點 8 折"), std::string::npos);

    account::setCurrentUser({"B12902003", "顧客丙", "資工系"});
    std::istringstream otherBuyerInput("0\n");
    std::ostringstream otherBuyerOutput;
    ui::Io otherBuyerIo{otherBuyerInput, otherBuyerOutput};
    ui::openFeature(otherBuyerIo, ui::Feature::AbandonedDeals);
    EXPECT_NE(otherBuyerOutput.str().find("目前沒有可購買的棄單餐點"), std::string::npos);

    account::setCurrentUser({"B12902002", "顧客乙", "資工系"});
    std::istringstream removeInput("1\n0\n");
    std::ostringstream removeOutput;
    ui::Io removeIo{removeInput, removeOutput};
    ui::openFeature(removeIo, ui::Feature::Cart);
    EXPECT_NE(removeOutput.str().find("棄單餐點 8 折"), std::string::npos);

    account::setCurrentUser({"B12902003", "顧客丙", "資工系"});
    std::istringstream purchaseAgainInput("1\n1\n0\n");
    std::ostringstream purchaseAgainOutput;
    ui::Io purchaseAgainIo{purchaseAgainInput, purchaseAgainOutput};
    ui::openFeature(purchaseAgainIo, ui::Feature::AbandonedDeals);
    EXPECT_NE(purchaseAgainOutput.str().find("已加入購物車並保留"), std::string::npos);
}

std::vector<cart::DeliveryCharge> twoStoreFees(int first = 20, int second = 15) {
    return {{1, first}, {2, second}};
}

TEST(CartModelTest, AddsAndCombinesItemsWithinStock) {
    cart::Cart cart;
    EXPECT_EQ(cart.addItem(burger(1), 3), cart::CartChangeResult::Ok);
    EXPECT_EQ(cart.addItem(burger(2), 3), cart::CartChangeResult::Ok);
    ASSERT_EQ(cart.items().size(), 1u);
    EXPECT_EQ(cart.items()[0].quantity, 3);
    EXPECT_EQ(cart.addItem(burger(1), 3), cart::CartChangeResult::InsufficientStock);
}

TEST(CartModelTest, RejectsSoldOutItemsAndSupportsQuantityChangesAndRemoval) {
    cart::Cart cart;
    EXPECT_EQ(cart.addItem(burger(1), 0), cart::CartChangeResult::SoldOut);
    EXPECT_EQ(cart.addItem(burger(1), -2), cart::CartChangeResult::InvalidItem);
    ASSERT_EQ(cart.addItem(burger(1), 5), cart::CartChangeResult::Ok);
    EXPECT_EQ(cart.setQuantity(101, 4, 5), cart::CartChangeResult::Ok);
    EXPECT_EQ(cart.setQuantity(101, 6, 5), cart::CartChangeResult::InsufficientStock);
    EXPECT_EQ(cart.setQuantity(101, 0), cart::CartChangeResult::InvalidItem);
    EXPECT_EQ(cart.setQuantity(999, 1), cart::CartChangeResult::ItemNotFound);
    EXPECT_TRUE(cart.removeItem(101));
    EXPECT_FALSE(cart.removeItem(101));
    EXPECT_TRUE(cart.empty());
}

TEST(CartModelTest, LimitsEachItemToMaxQuantity) {
    cart::Cart cart;
    EXPECT_EQ(cart.addItem(burger(cart::MAX_ITEM_QUANTITY + 1)), cart::CartChangeResult::QuantityOverflow);
    ASSERT_EQ(cart.addItem(burger(cart::MAX_ITEM_QUANTITY)), cart::CartChangeResult::Ok);
    EXPECT_EQ(cart.addItem(burger(1)), cart::CartChangeResult::QuantityOverflow);
    EXPECT_EQ(cart.setQuantity(101, cart::MAX_ITEM_QUANTITY + 1), cart::CartChangeResult::QuantityOverflow);
    EXPECT_EQ(cart.items()[0].quantity, cart::MAX_ITEM_QUANTITY);
}

TEST(CartPricingTest, ReturnsOriginalTotalWhenNoPromotionApplies) {
    const auto result = cart::findBestPrice({burger(2), tea(1)}, twoStoreFees(20, 15), {});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->itemSubtotal, 250);
    EXPECT_EQ(result.quote->deliveryFee, 35);
    EXPECT_EQ(result.quote->originalTotal, 285);
    EXPECT_TRUE(result.quote->promotionName.empty());
    EXPECT_EQ(result.quote->totalDiscount, 0);
    EXPECT_EQ(result.quote->amountDue, 285);
}

TEST(CartPricingTest, ChoosesTheLowestSingleEligiblePromotion) {
    const std::vector<cart::Promotion> promotions = {
        cart::StorePercentPromotion{"指定店家 9 折", 1, 10},
        cart::ItemPercentPromotion{"紅茶半價", 201, 50},
        cart::OrderPercentPromotion{"整筆 8 折優惠", 20},
        cart::FreeShippingPromotion{"滿額免運"},
    };
    const auto result = cart::findBestPrice({burger(2), tea(1)}, twoStoreFees(), promotions);

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->promotionName, "整筆 8 折優惠");
    EXPECT_EQ(result.quote->itemDiscount, 50);
    EXPECT_EQ(result.quote->deliveryDiscount, 0);
    EXPECT_EQ(result.quote->amountDue, 235);
}

TEST(CartPricingTest, DoesNotStackPromotions) {
    const std::vector<cart::Promotion> promotions = {
        cart::StorePercentPromotion{"店家折扣", 1, 10},
        cart::ItemPercentPromotion{"商品折扣", 201, 50},
    };
    const auto result = cart::findBestPrice({burger(2), tea(1)}, twoStoreFees(), promotions);

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->promotionName, "商品折扣");
    EXPECT_EQ(result.quote->itemDiscount, 25);
    EXPECT_EQ(result.quote->amountDue, 260);
}

TEST(CartPricingTest, DiscountsAllSelectedStoresWithoutDiscountingAbandonedMeals) {
    cart::CartLine abandonedLine = burger(1, 80);
    abandonedLine.abandonedMealId = 1;
    const std::vector<cart::CartLine> items = {
        burger(1),
        tea(1),
        {3, "非合作店", 301, "餐點", 200, 1},
        abandonedLine,
    };
    const auto result = cart::findBestPrice(
        items, {{1, 0}, {2, 0}, {3, 0}},
        {cart::StoreSetPercentPromotion{"合作店學生 9 折", {1, 2}, 10}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->itemSubtotal, 430);
    EXPECT_EQ(result.quote->itemDiscount, 15);
    EXPECT_EQ(result.quote->amountDue, 415);
    EXPECT_EQ(result.quote->itemDiscountStoreIds, (std::vector<int>{1, 2}));
}

TEST(CartPricingTest, AppliesFreeShippingPerStoreAtTheThreshold) {
    const auto result = cart::findBestPrice(
        {burger(1, 179), tea(1, 178)}, twoStoreFees(20, 15),
        {cart::FreeShippingPromotion{"滿 $179 免運"}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->promotionName, "滿 $179 免運");
    EXPECT_EQ(result.quote->deliveryDiscount, 20);
    ASSERT_EQ(result.quote->stores.size(), 2u);
    EXPECT_EQ(result.quote->stores[0].storeId, 1);
    EXPECT_EQ(result.quote->stores[0].deliveryPayable, 0);
    EXPECT_EQ(result.quote->stores[1].storeId, 2);
    EXPECT_EQ(result.quote->stores[1].deliveryPayable, 15);
}

TEST(CartPricingTest, RoundsPercentageDiscountHalfUpToWholeDollars) {
    const auto result = cart::findBestPrice(
        {burger(1, 15)}, {{1, 0}}, {cart::StorePercentPromotion{"9 折", 1, 10}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->itemDiscount, 2);
    EXPECT_EQ(result.quote->amountDue, 13);
}

TEST(CartPricingTest, HandlesMaximumWholeDollarDiscountWithoutOverflow) {
    const auto result = cart::findBestPrice(
        {burger(std::numeric_limits<int>::max(), 1)}, {{1, 0}},
        {cart::OrderPercentPromotion{"全額折抵", 100}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->itemDiscount, std::numeric_limits<int>::max());
    EXPECT_EQ(result.quote->amountDue, 0);
}

TEST(CartPricingTest, CalculatesBuyXGetYForRepeatedGroups) {
    const auto result = cart::findBestPrice(
        {burger(6)}, {{1, 0}}, {cart::BuyXGetYPromotion{"買二送一", 101, 2, 1}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->itemDiscount, 200);
    EXPECT_EQ(result.quote->amountDue, 400);
}

TEST(CartPricingTest, BreaksPriceTiesByPromotionName) {
    const auto result = cart::findBestPrice(
        {burger(1)}, {{1, 0}},
        {cart::OrderPercentPromotion{"B優惠", 10}, cart::OrderPercentPromotion{"A優惠", 10}});

    ASSERT_EQ(result.error, cart::PricingError::None);
    ASSERT_TRUE(result.quote.has_value());
    EXPECT_EQ(result.quote->promotionName, "A優惠");
}

TEST(CartPricingTest, ReportsInvalidAndIncompleteInputs) {
    EXPECT_EQ(cart::findBestPrice({}, {}, {}).error, cart::PricingError::EmptyCart);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {}, {}).error, cart::PricingError::MissingDeliveryCharge);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {{2, 10}}, {}).error,
              cart::PricingError::UnexpectedDeliveryCharge);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {{1, -1}}, {}).error,
              cart::PricingError::InvalidDeliveryCharge);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {{1, 0}, {1, 1}}, {}).error,
              cart::PricingError::InvalidDeliveryCharge);
    EXPECT_EQ(cart::findBestPrice({burger(1), burger(2)}, {{1, 0}}, {}).error,
              cart::PricingError::DuplicateItem);
    EXPECT_EQ(cart::findBestPrice({{1, "同店", 101, "餐點甲", 10, 1},
                                   {1, "不同店名", 102, "餐點乙", 10, 1}},
                                  {{1, 0}}, {})
                  .error,
              cart::PricingError::InvalidCartLine);
    EXPECT_EQ(cart::findBestPrice({{1, "測試店", 101, "無價格餐點", 0, 1}}, {{1, 0}}, {}).error,
              cart::PricingError::InvalidCartLine);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {{1, 0}},
                                  {cart::OrderPercentPromotion{"無效折扣", 101}})
                  .error,
              cart::PricingError::InvalidPromotion);
    EXPECT_EQ(cart::findBestPrice({burger(1)}, {{1, 0}},
                                  {cart::OrderPercentPromotion{"", 20}})
                  .error,
              cart::PricingError::InvalidPromotion);
    EXPECT_EQ(cart::findBestPrice(
                  {burger(1)}, {{1, 0}},
                  {cart::StoreSetPercentPromotion{"空店家名單", {}, 10}})
                  .error,
              cart::PricingError::InvalidPromotion);
    EXPECT_EQ(cart::findBestPrice(
                  {burger(1)}, {{1, 0}},
                  {cart::StoreSetPercentPromotion{"重複店家", {1, 1}, 10}})
                  .error,
              cart::PricingError::InvalidPromotion);
}

TEST(CartPricingTest, RejectsAmountsThatOverflowInt) {
    const auto result = cart::findBestPrice(
        {burger(std::numeric_limits<int>::max())}, {{1, 0}}, {});
    EXPECT_EQ(result.error, cart::PricingError::AmountOverflow);
    EXPECT_FALSE(result.quote.has_value());
}

TEST(CartScreenTest, MenuSelectionAddsItemAndCheckoutShowsPriceBreakdown) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_cart_screen_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            std::filesystem::remove_all(path);
            ui::setLang(ui::Lang::Zh);
        }
    } cleanup{dir};

    ui::setLang(ui::Lang::Zh);
    menu::registerMenuFeature(dir / "stores.txt");
    cart::registerCartFeatures(dir / "cart_data.txt");
    account::setCurrentUser({"B12902001", "測試顧客", "資工系"});

    ASSERT_FALSE(menu::catalog().stores().empty());
    const common::Store& store = menu::catalog().stores().front();
    ASSERT_FALSE(store.items.empty());
    const common::MenuItem& item = store.items.front();
    const std::string selection = store.name + "｜" + item.name;

    std::istringstream cartInput("0\n");
    std::ostringstream cartOutput;
    ui::Io cartIo{cartInput, cartOutput};
    ui::openFeature(cartIo, ui::Feature::Cart, selection);
    EXPECT_NE(cartOutput.str().find("已加入購物車"), std::string::npos);

    std::istringstream checkoutInput("0\n");
    std::ostringstream checkoutOutput;
    ui::Io checkoutIo{checkoutInput, checkoutOutput};
    ui::openFeature(checkoutIo, ui::Feature::PlaceOrder);
    EXPECT_NE(checkoutOutput.str().find("原價"), std::string::npos);
    EXPECT_NE(checkoutOutput.str().find("折後應付"), std::string::npos);
    EXPECT_EQ(checkoutOutput.str().find("棄單 8 折券"), std::string::npos);
    EXPECT_EQ(checkoutOutput.str().find("要離開結帳嗎"), std::string::npos);
}

TEST(CartScreenTest, AppliesStudentDiscountToLoggedInPartnerStore) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_student_partner_checkout_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        bool animationsEnabled;
        ~Cleanup() {
            account::logout();
            ui::setLang(ui::Lang::Zh);
            ui::setAnimationsEnabled(animationsEnabled);
            std::filesystem::remove_all(path);
        }
    } cleanup{dir, ui::animationsEnabled()};

    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    menu::registerMenuFeature(dir / "stores.txt");
    cart::registerCartFeatures(dir / "cart_data.txt", dir / "group_orders.txt",
                               dir / "abandoned_meals.txt");
    account::setCurrentUser({"B12902001", "測試顧客", "資工系"});

    const common::Store* store =
        menu::catalog().findStore(partners::partnerStoreIds().front());
    ASSERT_NE(store, nullptr);
    ASSERT_FALSE(store->items.empty());
    const common::MenuItem& item = store->items.front();
    const std::string selection = store->name + "｜" + item.name;

    std::istringstream addInput("0\n");
    std::ostringstream addOutput;
    ui::Io addIo{addInput, addOutput};
    ui::openFeature(addIo, ui::Feature::Cart, selection);
    EXPECT_NE(addOutput.str().find("已加入購物車"), std::string::npos);

    std::istringstream checkoutInput("0\n");
    std::ostringstream checkoutOutput;
    ui::Io checkoutIo{checkoutInput, checkoutOutput};
    ui::openFeature(checkoutIo, ui::Feature::PlaceOrder);

    const int expectedDiscount = (item.price * 10 + 50) / 100;
    EXPECT_NE(checkoutOutput.str().find("台大學生合作店 9 折（示範）"),
              std::string::npos);
    EXPECT_NE(checkoutOutput.str().find("折抵金額：$" + std::to_string(expectedDiscount)),
              std::string::npos);
}

TEST(CartScreenTest, AllocatesStudentDiscountOnlyToPartnerStoresInPaidOrder) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_student_partner_order_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        bool animationsEnabled;
        ~Cleanup() {
            account::logout();
            ui::setLang(ui::Lang::Zh);
            ui::setAnimationsEnabled(animationsEnabled);
            std::filesystem::remove_all(path);
        }
    } cleanup{dir, ui::animationsEnabled()};

    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    menu::registerMenuFeature(dir / "stores.txt");
    payment::registerPaymentFeature(dir / "payment_cards.txt");
    ranking::registerRankingFeature(dir / "dept_orders.txt");
    customer_orders::registerCustomerOrdersFeature(dir / "customer_orders.txt");
    cart::registerCartFeatures(dir / "cart_data.txt", dir / "group_orders.txt",
                               dir / "abandoned_meals.txt");
    const common::User user{"B12902001", "測試顧客", "資工系"};
    account::setCurrentUser(user);

    const common::Store* partnerStore =
        menu::catalog().findStore(partners::partnerStoreIds().front());
    const common::Store* otherStore = menu::catalog().findStore(1);
    ASSERT_NE(partnerStore, nullptr);
    ASSERT_NE(otherStore, nullptr);
    ASSERT_NE(partnerStore->id, otherStore->id);
    ASSERT_FALSE(partnerStore->items.empty());
    ASSERT_FALSE(otherStore->items.empty());

    const auto addFirstItem = [](const common::Store& store) {
        std::istringstream input("0\n");
        std::ostringstream output;
        ui::Io io{input, output};
        ui::openFeature(io, ui::Feature::Cart,
                        store.name + "｜" + store.items.front().name);
    };
    addFirstItem(*partnerStore);
    addFirstItem(*otherStore);

    // 備註存到暫存檔，測試結束換回預設位置
    order_notes::setDataPath(dir / "order_notes.txt");
    struct NotesPathReset {
        ~NotesPathReset() { order_notes::setDataPath(order_notes::DEFAULT_PATH); }
    } notesPathReset;

    // 1 小費（打錯字、負數、25）→ 2 寫第一家的備註（含「|」被拒，再打一次）→ 3 寫第二家的備註 → 4 現金付款
    std::istringstream checkoutInput("1\nabc\n-1\n25\n2\n少|辣\n第一家備註\n3\n第二家備註\n4\n0\n");
    std::ostringstream checkoutOutput;
    ui::Io checkoutIo{checkoutInput, checkoutOutput};
    ui::openFeature(checkoutIo, ui::Feature::PlaceOrder);
    const std::string checkoutText = checkoutOutput.str();
    EXPECT_NE(checkoutText.find("已選擇現金付款"), std::string::npos);
    EXPECT_NE(checkoutText.find("備註不能含「|」，請重新輸入。"), std::string::npos);
    EXPECT_NE(checkoutText.find("📝 第一家備註"), std::string::npos);  // 寫好後結帳畫面顯示在那家店下面
    EXPECT_EQ(checkoutText.find("備註沒有存到"), std::string::npos);
    // 結帳畫面上先出現的店家是 2 號備註選項
    const std::size_t partnerOption = checkoutText.find("寫備註給「" + partnerStore->name + "」");
    const std::size_t otherOption = checkoutText.find("寫備註給「" + otherStore->name + "」");
    ASSERT_NE(partnerOption, std::string::npos);
    ASSERT_NE(otherOption, std::string::npos);
    const std::string partnerNote = partnerOption < otherOption ? "第一家備註" : "第二家備註";
    const std::string otherNote = partnerOption < otherOption ? "第二家備註" : "第一家備註";

    const std::vector<const customer_orders::OrderRecord*> orders =
        customer_orders::orders().of(user.studentId);
    ASSERT_EQ(orders.size(), 1u);
    const customer_orders::OrderRecord& order = *orders.front();
    const int expectedDiscount =
        (partnerStore->items.front().price * 10 + 50) / 100;
    ASSERT_EQ(order.itemDiscount, expectedDiscount);
    const auto partnerOrder = std::find_if(
        order.stores.begin(), order.stores.end(), [partnerStore](const auto& storeOrder) {
            return storeOrder.storeId == partnerStore->id;
        });
    const auto otherOrder = std::find_if(
        order.stores.begin(), order.stores.end(), [otherStore](const auto& storeOrder) {
            return storeOrder.storeId == otherStore->id;
        });
    ASSERT_NE(partnerOrder, order.stores.end());
    ASSERT_NE(otherOrder, order.stores.end());
    EXPECT_EQ(partnerOrder->itemDiscount, expectedDiscount);
    EXPECT_EQ(otherOrder->itemDiscount, 0);
    // 每家店的備註各自存在自己的逐店訂單編號底下
    EXPECT_EQ(order_notes::noteOf(partnerOrder->id), partnerNote);
    EXPECT_EQ(order_notes::noteOf(otherOrder->id), otherNote);
}

TEST(CartScreenTest, CashAndSelectedCardPaymentsClearCartAndRecordOrders) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_checkout_payment_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        bool animationsEnabled;
        ~Cleanup() {
            account::logout();
            ui::setLang(ui::Lang::Zh);
            ui::setAnimationsEnabled(animationsEnabled);
            std::filesystem::remove_all(path);
        }
    } cleanup{dir, ui::animationsEnabled()};

    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    menu::registerMenuFeature(dir / "stores.txt");
    payment::registerPaymentFeature(dir / "payment_cards.txt");
    ranking::registerRankingFeature(dir / "dept_orders.txt");
    customer_orders::registerCustomerOrdersFeature(dir / "customer_orders.txt");
    const std::filesystem::path cartPath = dir / "cart_data.txt";
    cart::registerCartFeatures(cartPath, dir / "group_orders.txt", dir / "abandoned_meals.txt");
    const common::User user{"B12902001", "測試顧客", "資工系"};
    account::setCurrentUser(user);

    ASSERT_FALSE(menu::catalog().stores().empty());
    const common::Store& selectedStore = menu::catalog().stores().front();
    ASSERT_FALSE(selectedStore.items.empty());
    const common::MenuItem& selectedItem = selectedStore.items.front();
    const std::string selection = selectedStore.name + "｜" + selectedItem.name;

    const auto card = payment::cardStore().addCard(
        user.studentId, "4111111111111234", "12/99", "987");
    ASSERT_EQ(card.error, payment::CardError::None);
    ASSERT_TRUE(card.cardId.has_value());

    std::istringstream addForCash("0\n");
    std::ostringstream addForCashOutput;
    ui::Io addForCashIo{addForCash, addForCashOutput};
    ui::openFeature(addForCashIo, ui::Feature::Cart, selection);
    const int initialOrders = ranking::store().ordersOf(user.department);

    std::istringstream cashInput("1\nabc\n-1\n25\n3\n0\n");  // 2 是寫備註，3 才是現金
    std::ostringstream cashOutput;
    ui::Io cashIo{cashInput, cashOutput};
    ui::openFeature(cashIo, ui::Feature::PlaceOrder);
    EXPECT_NE(cashOutput.str().find("已選擇現金付款"), std::string::npos);
    EXPECT_NE(cashOutput.str().find("小費請輸入 0 到"), std::string::npos);
    EXPECT_NE(cashOutput.str().find("小費：$25"), std::string::npos);
    const int deliveryFee =
        selectedStore.area == "溫州街" || selectedStore.area == "公館" ? 15 : 25;
    const cart::PricingResult pricing = cart::findBestPrice(
        {{selectedStore.id, selectedStore.name, selectedItem.id, selectedItem.name,
          selectedItem.price, 1}},
        {{selectedStore.id, deliveryFee}},
        {cart::FreeShippingPromotion{"滿 $179 免運"}});
    ASSERT_TRUE(pricing.quote.has_value());
    EXPECT_NE(cashOutput.str().find(
                  "最終應付：$" + std::to_string(pricing.quote->amountDue + 25)),
              std::string::npos);
    EXPECT_EQ(ranking::store().ordersOf(user.department), initialOrders + 1);
    {
        std::ifstream file(cartPath);
        const std::string contents((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
        EXPECT_EQ(contents.find("\nI|"), std::string::npos);
    }

    std::istringstream addForCard("0\n");
    std::ostringstream addForCardOutput;
    ui::Io addForCardIo{addForCard, addForCardOutput};
    ui::openFeature(addForCardIo, ui::Feature::Cart, selection);

    std::istringstream cardInput("1\n0\n4\n1\n0\n");  // 2 是寫備註，4 才是信用卡
    std::ostringstream cardOutput;
    ui::Io cardIo{cardInput, cardOutput};
    ui::openFeature(cardIo, ui::Feature::PlaceOrder);
    EXPECT_NE(cardOutput.str().find("付款成功"), std::string::npos);
    EXPECT_EQ(ranking::store().ordersOf(user.department), initialOrders + 2);
    {
        std::ifstream file(cartPath);
        const std::string contents((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
        EXPECT_EQ(contents.find("\nI|"), std::string::npos);
    }
}

TEST(AbandonedMealStoreTest, PublishesAtEightyPercentAndPreventsDuplicatePurchase) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_abandoned_meal_store_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};

    cart::AbandonedMealStore store;
    std::string error;
    ASSERT_TRUE(store.load(dir / "abandoned_meals.txt", error)) << error;
    const auto offerId = store.publish("B12902001", 1, "測試便當店", 101, "招牌便當", 100, "2026-12-20 12:00", 1, 1);
    ASSERT_TRUE(offerId.has_value());
    EXPECT_EQ(cart::abandonedMealPrice(100), 80);
    EXPECT_EQ(store.purchase(*offerId, "B12902001"), cart::AbandonedMealResult::OwnOffer);
    EXPECT_EQ(store.purchase(*offerId, "B12902002"), cart::AbandonedMealResult::Ok);
    EXPECT_EQ(store.purchase(*offerId, "B12902003"), cart::AbandonedMealResult::NotAvailable);
    ASSERT_TRUE(store.save());

    cart::AbandonedMealStore reloaded;
    ASSERT_TRUE(reloaded.load(dir / "abandoned_meals.txt", error)) << error;
    const cart::AbandonedMealOffer* offer = reloaded.find(*offerId);
    ASSERT_NE(offer, nullptr);
    EXPECT_EQ(offer->buyerStudentId, "B12902002");
    EXPECT_EQ(offer->storeName, "測試便當店");
    EXPECT_EQ(offer->itemName, "招牌便當");
    EXPECT_EQ(reloaded.cancelPurchase(*offerId, ""), cart::AbandonedMealResult::InvalidBuyer);
    EXPECT_EQ(reloaded.cancelPurchase(*offerId, "B12902003"), cart::AbandonedMealResult::NotOwner);
    EXPECT_EQ(reloaded.cancelPurchase(*offerId, "B12902002"), cart::AbandonedMealResult::Ok);
    ASSERT_TRUE(reloaded.find(*offerId)->available());
}

TEST(AbandonedMealStoreTest, RejectsInvalidDataWithoutOverwritingIt) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_invalid_abandoned_meal_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};

    const std::filesystem::path path = dir / "abandoned_meals.txt";
    {
        std::ofstream file(path);
        ASSERT_TRUE(file);
        file << "ABANDONED_MEALS|1|2\nM|1|B12902001||1|101|100|測試店|\n";
    }

    cart::AbandonedMealStore store;
    std::string error;
    EXPECT_FALSE(store.load(path, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(store.save());
    std::ifstream file(path);
    const std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    EXPECT_EQ(contents, "ABANDONED_MEALS|1|2\nM|1|B12902001||1|101|100|測試店|\n");
}

TEST(CartScreenTest, PersistsCartChangesPerCustomerAcrossReloads) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_cart_persistence_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            std::filesystem::remove_all(path);
            ui::setLang(ui::Lang::Zh);
        }
    } cleanup{dir};

    ui::setLang(ui::Lang::Zh);
    menu::registerMenuFeature(dir / "stores.txt");
    const std::filesystem::path cartPath = dir / "cart_data.txt";
    cart::registerCartFeatures(cartPath);
    EXPECT_TRUE(std::filesystem::exists(cartPath));

    const common::Store* selectedStore = nullptr;
    const common::MenuItem* selectedItem = nullptr;
    for (const common::Store& store : menu::catalog().stores()) {
        for (const common::MenuItem& item : store.items) {
            if (item.stock != 0) {
                selectedStore = &store;
                selectedItem = &item;
                break;
            }
        }
        if (selectedItem != nullptr) {
            break;
        }
    }
    ASSERT_NE(selectedStore, nullptr);
    ASSERT_NE(selectedItem, nullptr);
    const std::string selection = selectedStore->name + "｜" + selectedItem->name;

    account::setCurrentUser({"B12902001", "顧客甲", "資工系"});
    std::istringstream addInput("0\n");
    std::ostringstream addOutput;
    ui::Io addIo{addInput, addOutput};
    ui::openFeature(addIo, ui::Feature::Cart, selection);
    EXPECT_NE(addOutput.str().find("已加入購物車"), std::string::npos);

    account::setCurrentUser({"B12902002", "顧客乙", "資工系"});
    std::istringstream otherUserInput("0\n");
    std::ostringstream otherUserOutput;
    ui::Io otherUserIo{otherUserInput, otherUserOutput};
    ui::openFeature(otherUserIo, ui::Feature::Cart);
    EXPECT_EQ(otherUserOutput.str().find(selectedItem->name), std::string::npos);

    cart::registerCartFeatures(cartPath);
    account::setCurrentUser({"B12902001", "顧客甲", "資工系"});
    std::istringstream changeInput("1\n2\n0\n");
    std::ostringstream changeOutput;
    ui::Io changeIo{changeInput, changeOutput};
    ui::openFeature(changeIo, ui::Feature::Cart);
    EXPECT_NE(changeOutput.str().find("×2"), std::string::npos);

    cart::registerCartFeatures(cartPath);
    std::istringstream reloadInput("0\n");
    std::ostringstream reloadOutput;
    ui::Io reloadIo{reloadInput, reloadOutput};
    ui::openFeature(reloadIo, ui::Feature::Cart);
    EXPECT_NE(reloadOutput.str().find("×2"), std::string::npos);

    std::istringstream removeInput("2\n0\n");
    std::ostringstream removeOutput;
    ui::Io removeIo{removeInput, removeOutput};
    ui::openFeature(removeIo, ui::Feature::Cart);
    EXPECT_NE(removeOutput.str().find("購物車目前是空的"), std::string::npos);

    cart::registerCartFeatures(cartPath);
    std::istringstream emptyInput("0\n");
    std::ostringstream emptyOutput;
    ui::Io emptyIo{emptyInput, emptyOutput};
    ui::openFeature(emptyIo, ui::Feature::Cart);
    EXPECT_EQ(emptyOutput.str().find(selectedItem->name), std::string::npos);
}

TEST(CartScreenTest, SkipsInvalidRowsAndReportsTheLoadWarning) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_cart_invalid_data_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            std::filesystem::remove_all(path);
            ui::setLang(ui::Lang::Zh);
        }
    } cleanup{dir};

    ui::setLang(ui::Lang::Zh);
    menu::registerMenuFeature(dir / "stores.txt");
    ASSERT_FALSE(menu::catalog().stores().empty());
    const common::Store& store = menu::catalog().stores().front();
    ASSERT_FALSE(store.items.empty());
    const common::MenuItem& item = store.items.front();
    const std::filesystem::path cartPath = dir / "cart_data.txt";
    std::filesystem::create_directories(dir);
    std::ofstream file(cartPath);
    ASSERT_TRUE(file);
    file << "CART|1\n"
         << "I|B12902001|" << store.id << '|' << item.id << "|1\n"
         << "I|INVALID|1|1|1\n";
    file.close();

    cart::registerCartFeatures(cartPath);
    account::setCurrentUser({"B12902001", "測試顧客", "資工系"});
    std::istringstream input("0\n");
    std::ostringstream output;
    ui::Io io{input, output};
    ui::openFeature(io, ui::Feature::Cart);

    EXPECT_NE(output.str().find(item.name), std::string::npos);
    EXPECT_NE(output.str().find("無效或已不可購買的餐點，已略過"), std::string::npos);
}

TEST(GroupOrderStoreTest, CreatesJoinsPersistsAndManagesMemberItems) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_group_order_store_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};

    cart::GroupOrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(dir / "group_orders.txt", error)) << error;
    const auto code = store.create("B12902001", 1);
    ASSERT_TRUE(code.has_value());
    EXPECT_EQ(*code, "000001");
    EXPECT_EQ(store.join("bad-code", "B12902002"), cart::GroupOrderResult::InvalidCode);
    EXPECT_EQ(store.join(*code, "B12902002"), cart::GroupOrderResult::Ok);
    EXPECT_EQ(store.join(*code, "B12902002"), cart::GroupOrderResult::AlreadyInGroup);
    EXPECT_FALSE(store.create("B12902002", 2).has_value());
    EXPECT_EQ(store.addItem("B12902002", 2, 201, 1, 5), cart::GroupOrderResult::StoreMismatch);
    EXPECT_EQ(store.addItem("B12902002", 1, 101, 2, 3), cart::GroupOrderResult::Ok);
    EXPECT_EQ(store.addItem("B12902002", 1, 101, 2, 3),
              cart::GroupOrderResult::InsufficientStock);
    EXPECT_EQ(store.addItem("B12902001", 1, 101, 1, 3), cart::GroupOrderResult::Ok);
    ASSERT_TRUE(store.save());

    cart::GroupOrderStore loaded;
    ASSERT_TRUE(loaded.load(dir / "group_orders.txt", error)) << error;
    const cart::GroupOrder* group = loaded.find(*code);
    ASSERT_NE(group, nullptr);
    ASSERT_EQ(group->participants.size(), 2u);
    ASSERT_EQ(group->items.size(), 2u);
    EXPECT_EQ(loaded.leave("B12902002"), cart::GroupOrderResult::Ok);
    EXPECT_EQ(loaded.leave("B12902001"), cart::GroupOrderResult::CreatorMustDisband);
    group = loaded.find(*code);
    ASSERT_NE(group, nullptr);
    ASSERT_EQ(group->items.size(), 1u);
    EXPECT_EQ(group->items.front().studentId, "B12902001");
    EXPECT_EQ(loaded.disband("B12902001"), cart::GroupOrderResult::Ok);
    ASSERT_TRUE(loaded.save());

    cart::GroupOrderStore reloaded;
    ASSERT_TRUE(reloaded.load(dir / "group_orders.txt", error)) << error;
    EXPECT_TRUE(reloaded.groups().empty());
    const auto nextCode = reloaded.create("B12902001", 1);
    ASSERT_TRUE(nextCode.has_value());
    EXPECT_EQ(*nextCode, "000002");
}

TEST(GroupOrderStoreTest, RejectsInvalidDataWithoutOverwritingIt) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_invalid_group_order_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};

    const std::filesystem::path path = dir / "group_orders.txt";
    {
        std::ofstream file(path);
        ASSERT_TRUE(file);
        file << "GROUP_ORDERS|1|2\nG|000001|B12902001|1\n";
    }

    cart::GroupOrderStore store;
    std::string error;
    EXPECT_FALSE(store.load(path, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(store.save());
    std::ifstream file(path);
    const std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    EXPECT_EQ(contents, "GROUP_ORDERS|1|2\nG|000001|B12902001|1\n");
}

TEST(CartScreenTest, GroupOrderSharesOneDeliveryFeeAndKeepsPersonalCartsSeparate) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_group_order_screen_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            std::filesystem::remove_all(path);
            ui::setLang(ui::Lang::Zh);
        }
    } cleanup{dir};

    ui::setLang(ui::Lang::Zh);
    menu::registerMenuFeature(dir / "stores.txt");
    cart::registerCartFeatures(dir / "cart_data.txt", dir / "group_orders.txt");
    ASSERT_FALSE(menu::catalog().stores().empty());

    const common::Store* selectedStore = nullptr;
    const common::MenuItem* selectedItem = nullptr;
    std::size_t selectedStoreIndex = 0;
    for (std::size_t i = 0; i < menu::catalog().stores().size() && selectedItem == nullptr; ++i) {
        const common::Store& store = menu::catalog().stores()[i];
        for (const common::MenuItem& item : store.items) {
            if (item.stock != 0) {
                selectedStore = &store;
                selectedItem = &item;
                selectedStoreIndex = i;
                break;
            }
        }
    }
    ASSERT_NE(selectedStore, nullptr);
    ASSERT_NE(selectedItem, nullptr);

    account::setCurrentUser({"B12902001", "顧客甲", "資工系"});
    std::istringstream createInput("1\n" + std::to_string(selectedStoreIndex + 1) + "\n0\n");
    std::ostringstream createOutput;
    ui::Io createIo{createInput, createOutput};
    ui::openFeature(createIo, ui::Feature::MergeOrder);
    EXPECT_NE(createOutput.str().find("000001"), std::string::npos);
    // 選完餐廳直接打開那家店的菜單（看得到餐點），從菜單返回後顯示拼單內容，「瀏覽菜單」按鈕直接指向這家店
    const std::string created = createOutput.str();
    const std::size_t menuPosition = created.find(selectedItem->name);
    ASSERT_NE(menuPosition, std::string::npos);
    EXPECT_NE(created.find("拼單已建立，代碼：000001", menuPosition), std::string::npos);
    EXPECT_NE(created.find("瀏覽「" + selectedStore->name + "」菜單"), std::string::npos);

    account::setCurrentUser({"B12902002", "顧客乙", "資工系"});
    std::istringstream joinInput("2\n000001\n0\n");
    std::ostringstream joinOutput;
    ui::Io joinIo{joinInput, joinOutput};
    ui::openFeature(joinIo, ui::Feature::MergeOrder);
    EXPECT_NE(joinOutput.str().find("已加入拼單"), std::string::npos);
    // 用代碼加入後也直接打開拼單那家店的菜單
    EXPECT_NE(joinOutput.str().find(selectedItem->name), std::string::npos);

    const std::string selection = selectedStore->name + "｜" + selectedItem->name;
    for (const common::User& user : {common::User{"B12902001", "顧客甲", "資工系"},
                                     common::User{"B12902002", "顧客乙", "資工系"}}) {
        account::setCurrentUser(user);
        std::istringstream addInput("0\n");
        std::ostringstream addOutput;
        ui::Io addIo{addInput, addOutput};
        ui::openFeature(addIo, ui::Feature::Cart, selection);
        EXPECT_NE(addOutput.str().find("已加入拼單"), std::string::npos);
    }

    const common::Store* otherStore = nullptr;
    const common::MenuItem* otherItem = nullptr;
    for (const common::Store& store : menu::catalog().stores()) {
        if (store.id == selectedStore->id) {
            continue;
        }
        for (const common::MenuItem& item : store.items) {
            if (item.stock != 0) {
                otherStore = &store;
                otherItem = &item;
                break;
            }
        }
        if (otherItem != nullptr) {
            break;
        }
    }
    ASSERT_NE(otherStore, nullptr);
    ASSERT_NE(otherItem, nullptr);
    account::setCurrentUser({"B12902002", "顧客乙", "資工系"});
    std::istringstream wrongStoreInput("0\n");
    std::ostringstream wrongStoreOutput;
    ui::Io wrongStoreIo{wrongStoreInput, wrongStoreOutput};
    ui::openFeature(wrongStoreIo, ui::Feature::Cart,
                    otherStore->name + "｜" + otherItem->name);
    EXPECT_NE(wrongStoreOutput.str().find("只能加入指定店家"), std::string::npos);

    std::istringstream personalCartInput("0\n");
    std::ostringstream personalCartOutput;
    ui::Io personalCartIo{personalCartInput, personalCartOutput};
    ui::openFeature(personalCartIo, ui::Feature::Cart);
    EXPECT_NE(personalCartOutput.str().find("購物車目前是空的"), std::string::npos);

    std::istringstream summaryInput("0\n");
    std::ostringstream summaryOutput;
    ui::Io summaryIo{summaryInput, summaryOutput};
    ui::openFeature(summaryIo, ui::Feature::PlaceOrder);
    const std::string summary = summaryOutput.str();
    EXPECT_NE(summary.find("B12902001"), std::string::npos);
    EXPECT_NE(summary.find("B12902002"), std::string::npos);
    EXPECT_NE(summary.find("拼單試算應付"), std::string::npos);
    const int groupSubtotal = selectedItem->price * 2;
    const int deliveryFee =
        selectedStore->area == "溫州街" || selectedStore->area == "公館" ? 15 : 25;
    const int amountDue = groupSubtotal + (groupSubtotal >= cart::FREE_SHIPPING_THRESHOLD ? 0 : deliveryFee);
    EXPECT_NE(summary.find("拼單餐點總小計：$" + std::to_string(groupSubtotal)), std::string::npos);
    EXPECT_NE(summary.find("拼單試算應付：$" + std::to_string(amountDue)), std::string::npos);
    const std::string feeLabel = "外送費（整筆只計一次）";
    const std::size_t feePosition = summary.find(feeLabel);
    ASSERT_NE(feePosition, std::string::npos);
    EXPECT_EQ(summary.find(feeLabel, feePosition + feeLabel.size()), std::string::npos);
}

}  // namespace

// 顧客甲、顧客乙各開一個前台視窗：乙的視窗（這裡直接改資料檔模擬另一個程式）存了自己的購物車、
// 建了拼單、刊登了棄單餐點之後，甲的視窗再存檔不會把乙的資料蓋掉，而且看得到乙的拼單和棄單餐點
TEST(CartScreenTest, OtherWindowsCartGroupAndMealsAreKeptAndVisible) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "foodpanda_cart_two_windows_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            std::filesystem::remove_all(path);
            ui::setLang(ui::Lang::Zh);
        }
    } cleanup{dir};
    ui::setLang(ui::Lang::Zh);
    menu::registerMenuFeature(dir / "stores.txt");
    const std::filesystem::path cartPath = dir / "cart_data.txt";
    const std::filesystem::path groupPath = dir / "group_orders.txt";
    const std::filesystem::path mealsPath = dir / "abandoned_meals.txt";
    cart::registerCartFeatures(cartPath, groupPath, mealsPath);

    const common::Store* store = nullptr;
    std::vector<const common::MenuItem*> items;
    for (const common::Store& candidate : menu::catalog().stores()) {
        items.clear();
        for (const common::MenuItem& item : candidate.items) {
            if (item.stock != 0) {
                items.push_back(&item);
            }
        }
        if (items.size() >= 2) {
            store = &candidate;
            break;
        }
    }
    ASSERT_NE(store, nullptr);
    const auto openCart = [&](const std::string& selection) {
        std::istringstream input("0\n");
        std::ostringstream output;
        ui::Io io{input, output};
        ui::openFeature(io, ui::Feature::Cart, selection);
        return output.str();
    };

    account::setCurrentUser({"B12902001", "顧客甲", "資工系"});
    EXPECT_NE(openCart(store->name + "｜" + items[0]->name).find("已加入購物車"), std::string::npos);

    // 乙的視窗：存了自己的購物車、建立拼單、刊登棄單餐點
    std::ofstream(cartPath, std::ios::app)
        << "I|B12902002|" << store->id << '|' << items[1]->id << "|3\n";
    std::string error;
    cart::GroupOrderStore otherGroups;
    ASSERT_TRUE(otherGroups.load(groupPath, error)) << error;
    const auto code = otherGroups.create("B12902002", store->id);
    ASSERT_TRUE(code.has_value());
    ASSERT_TRUE(otherGroups.save());
    cart::AbandonedMealStore otherMeals;
    ASSERT_TRUE(otherMeals.load(mealsPath, error)) << error;
    ASSERT_TRUE(otherMeals.publish("B12902002", store->id, store->name, items[1]->id, "乙的棄單餐點", 100,
                                   schedule::formatTime(schedule::nowTaipei()), 1, 1));
    ASSERT_TRUE(otherMeals.save());

    // 甲再加一道：存檔前先重新讀檔，乙的購物車還在
    EXPECT_NE(openCart(store->name + "｜" + items[1]->name).find("已加入購物車"), std::string::npos);
    const std::string carts = common::readFile(cartPath).value_or("");
    EXPECT_NE(carts.find("I|B12902002|" + std::to_string(store->id) + "|" + std::to_string(items[1]->id) + "|3"),
              std::string::npos);
    EXPECT_NE(carts.find("I|B12902001|" + std::to_string(store->id) + "|" + std::to_string(items[0]->id) + "|1"),
              std::string::npos);

    // 甲看得到乙剛刊登的棄單餐點
    {
        std::istringstream input("0\n");
        std::ostringstream output;
        ui::Io io{input, output};
        ui::openFeature(io, ui::Feature::AbandonedDeals);
        EXPECT_NE(output.str().find("乙的棄單餐點"), std::string::npos);
    }
    // 甲用乙的代碼加入拼單：兩個人都在檔案裡
    {
        std::istringstream input("2\n" + *code + "\n0\n");
        std::ostringstream output;
        ui::Io io{input, output};
        ui::openFeature(io, ui::Feature::MergeOrder);
        EXPECT_NE(output.str().find("已加入拼單"), std::string::npos);
    }
    cart::GroupOrderStore reloaded;
    ASSERT_TRUE(reloaded.load(groupPath, error)) << error;
    const cart::GroupOrder* group = reloaded.find(*code);
    ASSERT_NE(group, nullptr);
    EXPECT_EQ(group->participants, (std::vector<std::string>{"B12902002", "B12902001"}));
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        const std::string name = entry.path().filename().string();
        EXPECT_EQ(name.find(".lock"), std::string::npos) << name;
        EXPECT_EQ(name.find(".tmp"), std::string::npos) << name;
    }
}

// 結帳到一半（選好小費、選信用卡時）輸入 ~：回到前台首頁，沒有付款、沒有訂單，購物車內容保留，沒有殘留的鎖
TEST(CartScreenTest, TildeDuringCheckoutReturnsHomeAndKeepsCart) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "foodpanda_checkout_tilde_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        bool animationsEnabled;
        ~Cleanup() {
            account::logout();
            ui::setLang(ui::Lang::Zh);
            ui::setAnimationsEnabled(animationsEnabled);
            std::filesystem::remove_all(path);
        }
    } cleanup{dir, ui::animationsEnabled()};

    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    menu::registerMenuFeature(dir / "stores.txt");
    payment::registerPaymentFeature(dir / "payment_cards.txt");
    ranking::registerRankingFeature(dir / "dept_orders.txt");
    customer_orders::registerCustomerOrdersFeature(dir / "customer_orders.txt");
    const std::filesystem::path cartPath = dir / "cart_data.txt";
    cart::registerCartFeatures(cartPath, dir / "group_orders.txt", dir / "abandoned_meals.txt");
    const common::User user{"B12902002", "測試顧客", "資工系"};
    account::setCurrentUser(user);
    const auto card = payment::cardStore().addCard(user.studentId, "4111111111111234", "12/99", "987");
    ASSERT_EQ(card.error, payment::CardError::None);

    const common::Store& selectedStore = menu::catalog().stores().front();
    const std::string selection = selectedStore.name + "｜" + selectedStore.items.front().name;
    std::istringstream add("0\n");
    std::ostringstream addOutput;
    ui::Io addIo{add, addOutput};
    ui::openFeature(addIo, ui::Feature::Cart, selection);
    const int initialOrders = ranking::store().ordersOf(user.department);
    const std::size_t initialHistory = customer_orders::orders().of(user.studentId).size();

    // 首頁 1 → 結帳：1 選小費、25 元、4 信用卡付款（2 是寫備註），選卡時輸入 ~；回首頁後 0 離開
    int homeRenders = 0;
    std::istringstream in("1\n1\n25\n4\n~\n0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::runHome(io, [&homeRenders](ui::Hotkeys& keys) {
        ++homeRenders;
        keys.add([](ui::Io& inner) { ui::openFeature(inner, ui::Feature::PlaceOrder); });
        return ui::Block{"首頁"};
    }, {"首頁", "Home"});

    EXPECT_EQ(homeRenders, 2);
    EXPECT_TRUE(out.str().find("選擇付款信用卡") != std::string::npos);
    EXPECT_EQ(out.str().find("付款成功"), std::string::npos);
    EXPECT_EQ(ranking::store().ordersOf(user.department), initialOrders);
    EXPECT_EQ(customer_orders::orders().of(user.studentId).size(), initialHistory);
    {
        std::ifstream file(cartPath);
        const std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        EXPECT_NE(contents.find("\nI|"), std::string::npos);
    }
    for (const auto& entry : std::filesystem::recursive_directory_iterator(dir)) {
        EXPECT_EQ(entry.path().string().find(".lock"), std::string::npos) << entry.path();
    }
}

namespace {

// 去掉顏色碼的純文字
std::string plainText(const std::string& text) { return std::regex_replace(text, std::regex("\x1b\\[[0-9;]*m"), ""); }

// 前台首頁底列購物車那一段：從「🛒」到「去結帳」前面
std::string homeCartText() {
    ui::Hotkeys keys;
    std::string screen;
    for (const auto& line : ui::renderFrontend(keys)) {
        screen += plainText(line) + "\n";
    }
    const std::size_t start = screen.find("🛒");
    const std::size_t end = screen.find("去結帳", start);
    if (start == std::string::npos || end == std::string::npos) {
        return "";
    }
    std::string text = screen.substr(start, end - start);
    // 拿掉後面「去結帳」的號碼和空白：先去空白、再去號碼、再去空白
    text = text.substr(0, text.find_last_not_of(' ') + 1);
    text = text.substr(0, text.find_last_not_of("0123456789") + 1);
    text = text.substr(0, text.find_last_not_of(' ') + 1);
    return text;
}

// 打開購物車頁（沒有選餐點），回傳畫面上的「餐點小計：$金額」
std::string cartPageSubtotal() {
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::openFeature(io, ui::Feature::Cart);
    const std::string text = plainText(out.str());
    const std::size_t start = text.rfind("餐點小計：");
    if (start == std::string::npos) {
        return "";
    }
    const std::size_t end = text.find_first_of(" \x1b\n", start);
    return text.substr(start + std::string("餐點小計：").size(), end - start - std::string("餐點小計：").size());
}

void addToCart(const std::string& selection) {
    std::istringstream in("0\n");
    std::ostringstream out;
    ui::Io io{in, out};
    ui::openFeature(io, ui::Feature::Cart, selection);
}

}  // namespace

// 首頁底列的購物車件數和金額：加餐點跟著變、跟購物車頁的餐點小計一致、兩個顧客互不影響、結帳後變回空的
TEST(CartScreenTest, HomeCartSummaryFollowsCartForEachCustomer) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "foodpanda_home_cart_summary_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        bool animationsEnabled;
        ~Cleanup() {
            account::logout();
            ui::setLang(ui::Lang::Zh);
            ui::setAnimationsEnabled(animationsEnabled);
            std::filesystem::remove_all(path);
        }
    } cleanup{dir, ui::animationsEnabled()};

    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    menu::registerMenuFeature(dir / "stores.txt");
    payment::registerPaymentFeature(dir / "payment_cards.txt");
    ranking::registerRankingFeature(dir / "dept_orders.txt");
    customer_orders::registerCustomerOrdersFeature(dir / "customer_orders.txt");
    cart::registerCartFeatures(dir / "cart_data.txt", dir / "group_orders.txt", dir / "abandoned_meals.txt");

    const common::Store& store = menu::catalog().stores().front();
    ASSERT_GE(store.items.size(), 2u);
    const common::MenuItem& first = store.items[0];
    const common::MenuItem& second = store.items[1];
    const common::User alice{"B12902011", "顧客甲", "資工系"};
    const common::User bob{"B12902012", "顧客乙", "資工系"};

    account::setCurrentUser(alice);
    EXPECT_EQ(homeCartText(), "🛒 購物車是空的");

    addToCart(store.name + "｜" + first.name);
    addToCart(store.name + "｜" + first.name);
    addToCart(store.name + "｜" + second.name);
    const std::string aliceSubtotal = cartPageSubtotal();
    ASSERT_FALSE(aliceSubtotal.empty());
    EXPECT_EQ(aliceSubtotal, "$" + std::to_string(first.price * 2 + second.price));
    EXPECT_EQ(homeCartText(), "🛒 3 件 " + aliceSubtotal);  // 跟購物車頁的餐點小計一樣

    // 換另一個顧客：看不到甲的購物車，加的東西也不會算到甲身上
    account::setCurrentUser(bob);
    EXPECT_EQ(homeCartText(), "🛒 購物車是空的");
    addToCart(store.name + "｜" + second.name);
    EXPECT_EQ(homeCartText(), "🛒 1 件 $" + std::to_string(second.price));
    EXPECT_EQ(cartPageSubtotal(), "$" + std::to_string(second.price));
    account::setCurrentUser(alice);
    EXPECT_EQ(homeCartText(), "🛒 3 件 " + aliceSubtotal);

    // 甲用現金結帳（小費 0）：首頁變回空的，乙的購物車不受影響
    std::istringstream pay("1\n0\n3\n0\n");  // 1 小費 0；2 是寫備註，3 才是現金
    std::ostringstream payOutput;
    ui::Io payIo{pay, payOutput};
    ui::openFeature(payIo, ui::Feature::PlaceOrder);
    ASSERT_NE(payOutput.str().find("已選擇現金付款"), std::string::npos);
    EXPECT_EQ(homeCartText(), "🛒 購物車是空的");
    account::setCurrentUser(bob);
    EXPECT_EQ(homeCartText(), "🛒 1 件 $" + std::to_string(second.price));
}

namespace {

// 照順序一行一行給輸入；給第 i 行之前先執行 before(i)：模擬顧客看著畫面時，店家視窗做了事
class ScriptedLines : public std::streambuf {
public:
    ScriptedLines(std::vector<std::string> lines, std::function<void(std::size_t)> before)
        : lines_(std::move(lines)), before_(std::move(before)) {}

protected:
    int_type underflow() override {
        if (gptr() < egptr()) {
            return traits_type::to_int_type(*gptr());
        }
        if (next_ >= lines_.size()) {
            return traits_type::eof();
        }
        before_(next_);
        current_ = lines_[next_++] + "\n";
        setg(current_.data(), current_.data(), current_.data() + current_.size());
        return traits_type::to_int_type(*gptr());
    }

private:
    std::vector<std::string> lines_;
    std::function<void(std::size_t)> before_;
    std::size_t next_ = 0;
    std::string current_;
};

}  // namespace

// 餐點已經在購物車裡，店家視窗才改特價：購物車、結帳、首頁都要變成新價；
// 結帳畫面開著時才改價，按付款不會照舊價收，要顧客看過新金額再付一次，庫存只扣一次
TEST(CartScreenTest, StorePriceChangeUpdatesItemsAlreadyInCart) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "foodpanda_cart_price_change_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        bool animationsEnabled;
        ~Cleanup() {
            account::logout();
            ui::setLang(ui::Lang::Zh);
            ui::setAnimationsEnabled(animationsEnabled);
            std::filesystem::remove_all(path);
        }
    } cleanup{dir, ui::animationsEnabled()};
    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    menu::registerMenuFeature(dir / "stores.txt");
    payment::registerPaymentFeature(dir / "payment_cards.txt");
    ranking::registerRankingFeature(dir / "dept_orders.txt");
    customer_orders::registerCustomerOrdersFeature(dir / "customer_orders.txt");
    cart::registerCartFeatures(dir / "cart_data.txt", dir / "group_orders.txt", dir / "abandoned_meals.txt");

    const common::Store& store = menu::catalog().stores().front();
    const std::string selection = store.name + "｜" + store.items.front().name;
    const int itemId = store.items.front().id;
    const int price = store.items.front().price;
    ASSERT_GT(price, 30);
    const common::User user{"B12902061", "顧客甲", "資工系"};
    account::setCurrentUser(user);
    addToCart(selection);
    ASSERT_EQ(cartPageSubtotal(), "$" + std::to_string(price));

    menu::StoreCatalog storeWindow;  // 另一個程式（店家視窗）
    storeWindow.load(dir / "stores.txt");
    ASSERT_EQ(storeWindow.setStock(itemId, 5), menu::EditResult::Ok);
    ASSERT_EQ(storeWindow.setSalePrice(itemId, 30), menu::EditResult::Ok);
    EXPECT_EQ(cartPageSubtotal(), "$30");  // 直接進購物車頁就是新價

    ASSERT_EQ(storeWindow.setSalePrice(itemId, 25), menu::EditResult::Ok);
    ui::refreshData();  // 在首頁直接按 Enter
    EXPECT_EQ(homeCartText(), "🛒 1 件 $25");

    // 1、0：小費 0；3：現金付款。第一次按付款之前店家又改價，第二次按才付款
    ScriptedLines script({"1", "0", "3", "3", "0"}, [&](std::size_t line) {
        if (line == 2) {
            ASSERT_EQ(storeWindow.setSalePrice(itemId, 20), menu::EditResult::Ok);
        }
        if (line == 3) {
            EXPECT_TRUE(customer_orders::orders().of(user.studentId).empty());  // 第一次沒有成立訂單
            storeWindow.refresh();
            EXPECT_EQ(storeWindow.findItem(itemId)->stock, 5);  // 庫存有加回去
        }
    });
    std::istream in(&script);
    std::ostringstream out;
    ui::Io io{in, out};
    ui::openFeature(io, ui::Feature::PlaceOrder);
    const std::string text = plainText(out.str());
    EXPECT_NE(text.find("餐點小計 $25"), std::string::npos) << text;
    EXPECT_NE(text.find("店家剛更新了菜單，這次沒有付款"), std::string::npos) << text;
    EXPECT_NE(text.find("餐點小計 $20"), std::string::npos) << text;
    const auto history = customer_orders::orders().of(user.studentId);
    ASSERT_EQ(history.size(), 1u);
    EXPECT_EQ(history.front()->itemSubtotal, 20);
    EXPECT_EQ(history.front()->stores.front().items.front().unitPrice, 20);
    storeWindow.refresh();
    EXPECT_EQ(storeWindow.findItem(itemId)->stock, 4);
}

// 棄單餐點的 8 折價是刊登時定的，店家改價不影響；沒變的、不合理的價格不改
TEST(CartTest, UpdateMenuItemLeavesAbandonedMealsAlone) {
    cart::Cart items;
    cart::CartLine abandoned = burger(1, 80);
    abandoned.abandonedMealId = 7;
    ASSERT_EQ(items.addItem(burger(2)), cart::CartChangeResult::Ok);
    ASSERT_EQ(items.addItem(abandoned), cart::CartChangeResult::Ok);
    EXPECT_FALSE(items.updateMenuItem(101, "招牌便當", 100));
    EXPECT_FALSE(items.updateMenuItem(101, "招牌便當", 0));
    EXPECT_FALSE(items.updateMenuItem(999, "招牌便當", 50));
    EXPECT_TRUE(items.updateMenuItem(101, "招牌便當", 50));
    EXPECT_EQ(items.items()[0].unitPrice, 50);
    EXPECT_EQ(items.items()[0].quantity, 2);
    EXPECT_EQ(items.items()[1].unitPrice, 80);
}

// 購物車檔有壞行、另一個視窗改了檔案：首頁跟購物車頁一致、不會當掉；
// 另一個視窗替別的顧客存的購物車，直接按 Enter 後換那位顧客登入就看得到（自己的購物車照購物車模組的設計留在記憶體）
TEST(CartScreenTest, HomeCartSummaryWithBrokenFileAndOtherWindow) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "foodpanda_home_cart_broken_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            ui::setLang(ui::Lang::Zh);
            std::filesystem::remove_all(path);
        }
    } cleanup{dir};
    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    const std::filesystem::path cartPath = dir / "cart_data.txt";
    menu::registerMenuFeature(dir / "stores.txt");
    payment::registerPaymentFeature(dir / "payment_cards.txt");
    customer_orders::registerCustomerOrdersFeature(dir / "customer_orders.txt");
    cart::registerCartFeatures(cartPath, dir / "group_orders.txt", dir / "abandoned_meals.txt");

    const common::Store& store = menu::catalog().stores().front();
    const common::MenuItem& item = store.items.front();
    account::setCurrentUser({"B12902021", "顧客甲", "資工系"});
    addToCart(store.name + "｜" + item.name);
    addToCart(store.name + "｜" + item.name);
    const std::string price = "$" + std::to_string(item.price * 2);
    ASSERT_EQ(homeCartText(), "🛒 2 件 " + price);

    // 另一個視窗：把甲那一行複製成乙的購物車，再加一行壞掉的
    const std::string saved = common::readFile(cartPath).value_or("");
    const std::size_t row = saved.find("B12902021");
    ASSERT_NE(row, std::string::npos);
    std::string bobRow = saved.substr(saved.rfind('\n', row) + 1);
    bobRow = bobRow.substr(0, bobRow.find('\n') + 1);
    bobRow.replace(bobRow.find("B12902021"), 9, "B12902022");
    ASSERT_TRUE(common::writeFileAtomically(cartPath, saved + bobRow + "壞掉的一行|x|y\n"));

    std::istringstream in("\n0\n");  // 首頁直接按 Enter 重新整理
    std::ostringstream out;
    ui::Io io{in, out};
    std::vector<std::string> frames;
    ui::runHome(io, [&](ui::Hotkeys& keys) {
        ui::Block screen = ui::renderFrontend(keys);
        frames.push_back(homeCartText());
        return screen;
    }, {"首頁", "Home"});
    ASSERT_EQ(frames.size(), 2u);
    EXPECT_EQ(frames[1], "🛒 2 件 " + price);  // 甲自己的購物車不變
    EXPECT_EQ(cartPageSubtotal(), price);
    account::setCurrentUser({"B12902022", "顧客乙", "資工系"});
    EXPECT_EQ(homeCartText(), "🛒 2 件 " + price);  // 乙的購物車是另一個視窗剛存的
    EXPECT_EQ(cartPageSubtotal(), price);

    // 程式重開時讀到有壞行的檔：壞行略過、不會當掉，首頁跟購物車頁一致
    cart::registerCartFeatures(cartPath, dir / "group_orders.txt", dir / "abandoned_meals.txt");
    account::setCurrentUser({"B12902021", "顧客甲", "資工系"});
    EXPECT_EQ(homeCartText(), "🛒 2 件 " + price);
    EXPECT_EQ(cartPageSubtotal(), price);
    account::setCurrentUser({"B12902023", "沒加過的人", "資工系"});
    EXPECT_EQ(homeCartText(), "🛒 購物車是空的");
}

// ── 棄單每月刊登次數 ──

TEST(AbandonedMealStoreTest, LimitsThreeListingsPerSellerPerCalendarMonth) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_abandoned_meal_monthly_limit_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};

    cart::AbandonedMealStore store;
    std::string error;
    ASSERT_TRUE(store.load(dir / "abandoned_meals.txt", error)) << error;
    int nextSourceOrder = 1;  // 每次用不同的來源訂單，只測每月次數
    const auto publishAt = [&store, &nextSourceOrder](const std::string& seller, const std::string& time) {
        return store.publish(seller, 1, "測試便當店", 101, "招牌便當", 100, time, nextSourceOrder++, 1);
    };
    const auto first = publishAt("B12902001", "2026-12-01 00:00");
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(publishAt("B12902001", "2026-12-15 12:00").has_value());
    // 被別人買走的也算次數
    EXPECT_EQ(store.purchase(*first, "B12902002"), cart::AbandonedMealResult::Ok);
    ASSERT_TRUE(publishAt("B12902001", "2026-12-31 23:59").has_value());
    EXPECT_EQ(store.publishedInMonth("B12902001", "2026-12"), 3);
    EXPECT_FALSE(publishAt("B12902001", "2026-12-31 23:59").has_value());  // 第 4 次不行
    EXPECT_TRUE(publishAt("B12902002", "2026-12-31 23:59").has_value());   // 別人不受影響
    EXPECT_TRUE(publishAt("B12902001", "2027-01-01 00:00").has_value());   // 下個月 1 日重新計算
    EXPECT_FALSE(publishAt("B12902001", "不是時間").has_value());
    EXPECT_EQ(store.publishedInMonth("B12902001", "2027-01"), 1);

    // 刊登時間存檔讀回不變，次數也一樣
    ASSERT_TRUE(store.save());
    const std::string contents = common::readFile(dir / "abandoned_meals.txt").value_or("");
    EXPECT_EQ(contents.rfind("ABANDONED_MEALS|3|", 0), 0u);
    EXPECT_NE(contents.find("|測試便當店|招牌便當|2026-12-01 00:00|1\n"), std::string::npos);
    cart::AbandonedMealStore reloaded;
    ASSERT_TRUE(reloaded.load(dir / "abandoned_meals.txt", error)) << error;
    EXPECT_EQ(reloaded.publishedInMonth("B12902001", "2026-12"), 3);
    EXPECT_EQ(reloaded.find(*first)->publishedAt, "2026-12-01 00:00");
}

TEST(AbandonedMealStoreTest, ReadsVersionOneFileAndRejectsBadPublishTime) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_abandoned_meal_version_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};
    const std::filesystem::path path = dir / "abandoned_meals.txt";

    // 加上次數限制前的版本 1（9 欄、沒有刊登時間）照樣讀得懂，舊刊登不算次數
    std::ofstream(path) << "ABANDONED_MEALS|1|2\nM|1|B12902001||1|101|100|測試店|招牌便當\n";
    cart::AbandonedMealStore store;
    std::string error;
    ASSERT_TRUE(store.load(path, error)) << error;
    ASSERT_NE(store.find(1), nullptr);
    EXPECT_EQ(store.find(1)->publishedAt, "");
    EXPECT_EQ(store.publishedInMonth("B12902001", "2026-12"), 0);
    EXPECT_EQ(store.find(1)->sourceStoreOrderId, 0);
    ASSERT_TRUE(store.save());  // 存回去變版本 3，舊刊登的時間欄是空的、來源訂單是 0
    EXPECT_EQ(common::readFile(path).value_or(""),
              "ABANDONED_MEALS|3|2\nM|1|B12902001||1|101|100|測試店|招牌便當||0\n");

    // 版本 2（有刊登時間、沒有來源訂單）也讀得懂
    std::ofstream(path, std::ios::trunc) << "ABANDONED_MEALS|2|2\nM|1|B12902001||1|101|100|測試店|招牌便當|2026-12-20 12:00\n";
    cart::AbandonedMealStore versionTwo;
    ASSERT_TRUE(versionTwo.load(path, error)) << error;
    EXPECT_EQ(versionTwo.find(1)->publishedAt, "2026-12-20 12:00");
    EXPECT_EQ(versionTwo.find(1)->sourceStoreOrderId, 0);

    // 來源訂單編號不是非負整數：整份拒絕載入
    std::ofstream(path, std::ios::trunc) << "ABANDONED_MEALS|3|2\nM|1|B12902001||1|101|100|測試店|招牌便當||-1\n";
    cart::AbandonedMealStore badSource;
    EXPECT_FALSE(badSource.load(path, error));

    // 刊登時間格式不對：整份拒絕載入、不覆寫原檔
    const std::string broken = "ABANDONED_MEALS|2|2\nM|1|B12902001||1|101|100|測試店|招牌便當|12月20日\n";
    std::ofstream(path, std::ios::trunc) << broken;
    cart::AbandonedMealStore brokenStore;
    EXPECT_FALSE(brokenStore.load(path, error));
    EXPECT_FALSE(brokenStore.save());
    EXPECT_EQ(common::readFile(path).value_or(""), broken);
}

// 每份訂過的餐點只能刊登一次：同一筆訂單訂 2 份最多刊登 2 次，別的餐點、別的訂單各自計算；沒有來源訂單不能刊登
TEST(AbandonedMealStoreTest, ListsEachOrderedPortionOnlyOnce) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "foodpanda_abandoned_meal_source_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};

    cart::AbandonedMealStore store;
    std::string error;
    ASSERT_TRUE(store.load(dir / "abandoned_meals.txt", error)) << error;
    const std::string now = "2026-12-20 12:00";
    EXPECT_TRUE(store.publish("B12902001", 1, "測試便當店", 101, "招牌便當", 100, now, 5, 2).has_value());
    const auto second = store.publish("B12902001", 1, "測試便當店", 101, "招牌便當", 100, now, 5, 2);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(store.listedFromOrder(5, 101), 2);
    EXPECT_FALSE(store.publish("B12902001", 1, "測試便當店", 101, "招牌便當", 100, now, 5, 2).has_value());
    EXPECT_TRUE(store.publish("B12902001", 1, "測試便當店", 102, "排骨便當", 110, now, 5, 1).has_value());
    EXPECT_FALSE(store.publish("B12902001", 1, "測試便當店", 101, "招牌便當", 100, now, 0, 1).has_value());
    EXPECT_FALSE(store.publish("B12902001", 1, "測試便當店", 101, "招牌便當", 100, now, 6, 0).has_value());
    // 存檔失敗時撤回的刊登不算：撤回後那一份可以再刊登
    ASSERT_EQ(store.remove(*second, "B12902001"), cart::AbandonedMealResult::Ok);
    EXPECT_EQ(store.listedFromOrder(5, 101), 1);

    ASSERT_TRUE(store.save());
    cart::AbandonedMealStore reloaded;
    ASSERT_TRUE(reloaded.load(dir / "abandoned_meals.txt", error)) << error;
    EXPECT_EQ(reloaded.listedFromOrder(5, 101), 1);
    EXPECT_EQ(reloaded.listedFromOrder(5, 102), 1);
}


// 只能刊登自己今天的訂單裡、店家已接單、沒有客訴的餐點，每份一次；不能從菜單隨便挑
TEST(CartScreenTest, ListsOnlyOwnAcceptedMealsFromToday) {
    AbandonedScreenFixture fixture("foodpanda_abandoned_meal_source_screen_test");
    ASSERT_FALSE(menu::catalog().stores().empty());
    const std::string me = "B12902001";
    const std::string noMeals = "目前沒有可以刊登的餐點";
    account::setCurrentUser({me, "顧客甲", "資工系"});

    // 沒有訂單；別人的訂單；店家還沒接單；昨天的訂單：都不能刊登
    EXPECT_NE(runAbandonedScreen("1\n0\n").find(noMeals), std::string::npos);
    placeOrder("B12902002", today(), 1, true);
    const int waiting = placeOrder(me, today(), 1, false);
    const auto yesterday = schedule::formatTime(schedule::nowTaipei() - std::chrono::hours{24});
    placeOrder(me, yesterday, 1, true);
    EXPECT_NE(runAbandonedScreen("1\n0\n").find(noMeals), std::string::npos);

    // 店家接單後：列出這份餐點，訂 2 份可以刊登 2 次，第 3 次就沒有可刊登的了
    std::string error;
    ASSERT_TRUE(customer_orders::orders().markDelivering(waiting, menu::catalog().stores().front().id, error));
    const int twoPortions = placeOrder(me, today(), 2, true);
    // 清單順序不寫死：先看清單，用訂單編號找出那一列的號碼
    const std::string listing = runAbandonedScreen("1\n0\n0\n");
    std::smatch row;
    ASSERT_TRUE(std::regex_search(listing, row,
                                  std::regex("(\\d+)\\. [^\\n]*（訂單 #" + std::to_string(twoPortions) +
                                             "，還可以刊登 2 份）")))
        << listing;
    const std::string pick = row[1].str();
    const std::string listed = runAbandonedScreen("1\n" + pick + "\n1\n1\n" + pick + "\n1\n0\n");
    EXPECT_NE(listed.find("還可以刊登 1 份"), std::string::npos);
    EXPECT_NE(listed.find("餐點已刊登"), std::string::npos);
    // 2 份都刊登了：清單裡不會再出現這筆訂單（另一筆訂單的餐點還在）
    const std::string after = runAbandonedScreen("1\n0\n0\n");
    EXPECT_EQ(after.find("訂單 #" + std::to_string(twoPortions)), std::string::npos);
    EXPECT_NE(after.find("訂單 #" + std::to_string(waiting)), std::string::npos);
    cart::AbandonedMealStore saved;
    ASSERT_TRUE(saved.load(fixture.dir / "abandoned_meals.txt", error)) << error;
    EXPECT_EQ(saved.listedFromOrder(twoPortions, menu::catalog().stores().front().items.front().id), 2);
    EXPECT_EQ(saved.offers().front().sourceStoreOrderId, twoPortions);
    EXPECT_EQ(saved.offers().front().originalPrice, menu::catalog().stores().front().items.front().price);

    // 已經申請客訴的訂單不能刊登（不能拿了退款又把餐點賣掉）
    AbandonedScreenFixture fresh("foodpanda_abandoned_meal_complaint_screen_test");
    account::setCurrentUser({me, "顧客甲", "資工系"});
    const int complained = placeOrder(me, today(), 1, true);
    complaint::Complaint draft;
    draft.studentId = me;
    draft.orderId = complained;
    draft.storeId = menu::catalog().stores().front().id;
    draft.time = schedule::nowTaipei();
    draft.category = complaint::Category::Food;
    draft.description = "餐點不新鮮";
    draft.refund = 0;
    ASSERT_NE(complaint::complaints().add(draft), 0);
    EXPECT_NE(runAbandonedScreen("1\n0\n").find(noMeals), std::string::npos);
}

TEST(CartScreenTest, FourthListingInAMonthIsBlockedAndOwnListingCannotBeBought) {
    AbandonedScreenFixture fixture("foodpanda_abandoned_meal_limit_screen_test");
    ASSERT_FALSE(menu::catalog().stores().empty());
    // 今天訂了 4 份、店家已接單：份數夠，只測每月次數
    account::setCurrentUser({"B12902001", "顧客甲", "資工系"});
    placeOrder("B12902001", today(), 4, true);

    // 自己的刊登沒有購買按鈕，所以刊登一直是 1 號：連續刊登 3 次（刊登、選餐點、確認）→ 第 4 次按刊登被擋 → 離開
    const std::string text = runAbandonedScreen("1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n0\n");
    EXPECT_NE(text.find("本月還可以刊登 3 次"), std::string::npos);
    EXPECT_NE(text.find("本月還可以刊登 0 次"), std::string::npos);
    EXPECT_NE(text.find("本月已刊登 3 次棄單餐點，下個月 1 日才能再刊登。"), std::string::npos);
    EXPECT_NE(text.find("（你的刊登）"), std::string::npos);  // 自己剛棄的單只能看、不能買

    std::string error;
    cart::AbandonedMealStore saved;
    ASSERT_TRUE(saved.load(fixture.dir / "abandoned_meals.txt", error)) << error;
    EXPECT_EQ(saved.offers().size(), 3u);
    EXPECT_EQ(saved.publishedInMonth("B12902001", today().substr(0, 7)), 3);
}

// 第 14 項：付款前就檢查月餐費上限；超過時先提醒，0 取消（不付款、購物車不動），1 繼續付款
TEST(CartScreenTest, MonthlyBudgetIsCheckedBeforePayment) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "foodpanda_budget_before_payment_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        bool animationsEnabled;
        ~Cleanup() {
            account::logout();
            // 換成空的訂單資料：這裡設的月上限不能留給之後的測試
            customer_orders::registerCustomerOrdersFeature(path / "empty_orders.txt");
            ui::setLang(ui::Lang::Zh);
            ui::setAnimationsEnabled(animationsEnabled);
            std::filesystem::remove_all(path);
        }
    } cleanup{dir, ui::animationsEnabled()};
    ui::setLang(ui::Lang::Zh);
    ui::setAnimationsEnabled(false);
    menu::registerMenuFeature(dir / "stores.txt");
    payment::registerPaymentFeature(dir / "payment_cards.txt");
    ranking::registerRankingFeature(dir / "dept_orders.txt");
    customer_orders::registerCustomerOrdersFeature(dir / "customer_orders.txt");
    cart::registerCartFeatures(dir / "cart_data.txt", dir / "group_orders.txt", dir / "abandoned_meals.txt");
    const common::User user{"B12902001", "測試顧客", "資工系"};
    account::setCurrentUser(user);
    std::string error;
    ASSERT_TRUE(customer_orders::orders().setMonthlyBudget(user.studentId, 1, error)) << error;

    const common::Store& store = menu::catalog().stores().front();
    ASSERT_FALSE(store.items.empty());
    const auto addToCart = [&] {
        std::istringstream in("0\n");
        std::ostringstream out;
        ui::Io io{in, out};
        ui::openFeature(io, ui::Feature::Cart, store.name + "｜" + store.items.front().name);
    };
    addToCart();

    // 小費 0 → 3 現金 → 提醒超過上限 → 0 取消
    std::istringstream cancelInput("1\n0\n3\n0\n0\n");
    std::ostringstream cancelOutput;
    ui::Io cancelIo{cancelInput, cancelOutput};
    ui::openFeature(cancelIo, ui::Feature::PlaceOrder);
    EXPECT_NE(cancelOutput.str().find("超過月上限"), std::string::npos);
    EXPECT_NE(cancelOutput.str().find("已取消付款，購物車沒有變動"), std::string::npos);
    EXPECT_EQ(cancelOutput.str().find("已選擇現金付款"), std::string::npos);
    EXPECT_TRUE(customer_orders::orders().of(user.studentId).empty());

    // 同樣的購物車，這次選 1 繼續付款
    std::istringstream payInput("1\n0\n3\n1\n0\n");
    std::ostringstream payOutput;
    ui::Io payIo{payInput, payOutput};
    ui::openFeature(payIo, ui::Feature::PlaceOrder);
    EXPECT_NE(payOutput.str().find("超過月上限"), std::string::npos);
    EXPECT_NE(payOutput.str().find("已選擇現金付款"), std::string::npos);
    EXPECT_EQ(customer_orders::orders().of(user.studentId).size(), 1u);

    // 沒設上限的人不會被問
    const common::User other{"B12902002", "另一位", "資工系"};
    account::setCurrentUser(other);
    addToCart();
    std::istringstream otherInput("1\n0\n3\n0\n");
    std::ostringstream otherOutput;
    ui::Io otherIo{otherInput, otherOutput};
    ui::openFeature(otherIo, ui::Feature::PlaceOrder);
    EXPECT_EQ(otherOutput.str().find("超過月上限"), std::string::npos);
    EXPECT_NE(otherOutput.str().find("已選擇現金付款"), std::string::npos);
}

// 第 15(b) 項：拼單頁不能付款，畫面清楚寫是「試算」、訂單還沒送出
TEST(CartScreenTest, GroupOrderPageSaysItIsOnlyAnEstimate) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "foodpanda_group_estimate_text_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            account::logout();
            ui::setLang(ui::Lang::Zh);
            std::filesystem::remove_all(path);
        }
    } cleanup{dir};
    ui::setLang(ui::Lang::Zh);
    menu::registerMenuFeature(dir / "stores.txt");
    cart::registerCartFeatures(dir / "cart_data.txt", dir / "group_orders.txt");
    account::setCurrentUser({"B12902001", "顧客甲", "資工系"});
    std::istringstream input("1\n1\n0\n");  // 建立拼單、選第 1 家店
    std::ostringstream output;
    ui::Io io{input, output};
    ui::openFeature(io, ui::Feature::MergeOrder);
    EXPECT_NE(output.str().find("拼單金額試算；要下單請由發起人按「移到我的購物車結帳」一次付清"), std::string::npos);
    EXPECT_NE(output.str().find("多人拼單（金額試算）"), std::string::npos);
    EXPECT_EQ(output.str().find("付款成功"), std::string::npos);
}

TEST(GroupOrderStoreTest, CheckoutIsCreatorOnlyNeedsItemsHappensOnceAndPersists) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "foodpanda_group_checkout_store_test";
    std::filesystem::remove_all(dir);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::filesystem::remove_all(path); }
    } cleanup{dir};
    const std::filesystem::path path = dir / "group_orders.txt";

    cart::GroupOrderStore store;
    std::string error;
    ASSERT_TRUE(store.load(path, error)) << error;
    const auto code = store.create("B12902001", 1);
    ASSERT_TRUE(code.has_value());
    ASSERT_EQ(store.join(*code, "B12902002"), cart::GroupOrderResult::Ok);
    EXPECT_EQ(store.checkout("B12902001"), cart::GroupOrderResult::EmptyGroup);
    ASSERT_EQ(store.addItem("B12902002", 1, 101, 1), cart::GroupOrderResult::Ok);
    EXPECT_EQ(store.checkout("B12902002"), cart::GroupOrderResult::NotCreator);
    EXPECT_EQ(store.checkout("B12902001"), cart::GroupOrderResult::Ok);
    EXPECT_EQ(store.checkout("B12902001"), cart::GroupOrderResult::AlreadyCheckedOut);
    ASSERT_TRUE(store.save());

    // 存檔再讀回來還是「已結帳」：不能加、改、刪餐點，也不能有新成員加入；成員還是可以退出
    cart::GroupOrderStore loaded;
    ASSERT_TRUE(loaded.load(path, error)) << error;
    const cart::GroupOrder* group = loaded.find(*code);
    ASSERT_NE(group, nullptr);
    EXPECT_TRUE(group->checkedOut);
    EXPECT_EQ(loaded.checkout("B12902001"), cart::GroupOrderResult::AlreadyCheckedOut);
    EXPECT_EQ(loaded.addItem("B12902002", 1, 101, 1), cart::GroupOrderResult::AlreadyCheckedOut);
    EXPECT_EQ(loaded.addItem("B12902001", 1, 102, 1), cart::GroupOrderResult::AlreadyCheckedOut);
    EXPECT_EQ(loaded.setQuantity("B12902002", 101, 3), cart::GroupOrderResult::AlreadyCheckedOut);
    EXPECT_FALSE(loaded.removeItem("B12902002", 101));
    EXPECT_EQ(loaded.join(*code, "B12902003"), cart::GroupOrderResult::AlreadyCheckedOut);
    ASSERT_EQ(loaded.find(*code)->items.size(), 1u);
    EXPECT_EQ(loaded.leave("B12902002"), cart::GroupOrderResult::Ok);

    // 指到不存在拼單的結帳狀態列是壞資料：不讀、不覆寫
    std::ofstream(path, std::ios::app) << "C|000099\n";
    const std::string before = common::readFile(path).value_or("");
    cart::GroupOrderStore broken;
    EXPECT_FALSE(broken.load(path, error));
    EXPECT_EQ(common::readFile(path).value_or(""), before);
}

namespace {

// 拼單結帳畫面測試共用：準備一家有庫存的店，發起人 B12902001 建好拼單、B12902002 加入
struct GroupCheckoutFixture {
    std::filesystem::path dir;
    std::filesystem::path cartPath;
    std::filesystem::path groupPath;
    const common::Store* store = nullptr;
    std::vector<const common::MenuItem*> items;
    std::string code;

    explicit GroupCheckoutFixture(const std::string& name)
        : dir(std::filesystem::temp_directory_path() / name),
          cartPath(dir / "cart_data.txt"),
          groupPath(dir / "group_orders.txt") {
        std::filesystem::remove_all(dir);
        ui::setLang(ui::Lang::Zh);
        menu::registerMenuFeature(dir / "stores.txt");
        for (const common::Store& candidate : menu::catalog().stores()) {
            items.clear();
            for (const common::MenuItem& item : candidate.items) {
                if (item.stock < 0 || item.stock >= 5) {
                    items.push_back(&item);
                }
            }
            if (items.size() >= 2) {
                store = &candidate;
                break;
            }
        }
    }
    ~GroupCheckoutFixture() {
        account::logout();
        ui::setLang(ui::Lang::Zh);
        std::filesystem::remove_all(dir);
    }

    // 另一個視窗（直接用另一份 GroupOrderStore 讀寫同一個檔）建拼單；memberItems 是成員加的份數
    void createGroup(bool withItems) {
        cart::GroupOrderStore other;
        std::string error;
        ASSERT_TRUE(other.load(groupPath, error)) << error;
        const auto created = other.create("B12902001", store->id);
        ASSERT_TRUE(created.has_value());
        code = *created;
        ASSERT_EQ(other.join(code, "B12902002"), cart::GroupOrderResult::Ok);
        if (withItems) {
            ASSERT_EQ(other.addItem("B12902001", store->id, items[0]->id, 1), cart::GroupOrderResult::Ok);
            ASSERT_EQ(other.addItem("B12902002", store->id, items[0]->id, 1), cart::GroupOrderResult::Ok);
        }
        ASSERT_TRUE(other.save());
    }

    std::string run(const common::User& user, ui::Feature feature, const std::string& keys,
                    const std::string& selection = {}) {
        account::setCurrentUser(user);
        std::istringstream input(keys);
        std::ostringstream output;
        ui::Io io{input, output};
        ui::openFeature(io, feature, selection);
        return output.str();
    }

    std::string cartLine(const common::MenuItem& item, int quantity) const {
        return "I|B12902001|" + std::to_string(store->id) + "|" + std::to_string(item.id) + "|" +
               std::to_string(quantity) + "\n";
    }
};

const common::User GROUP_CREATOR{"B12902001", "顧客甲", "資工系"};
const common::User GROUP_MEMBER{"B12902002", "顧客乙", "資工系"};

std::size_t countOf(const std::string& text, const std::string& part) {
    std::size_t count = 0;
    for (std::size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) {
        ++count;
    }
    return count;
}

}  // namespace

// 發起人按「移到我的購物車結帳」（建立者的拼單頁第 4 個選項）：全部餐點合併進購物車、直接打開結帳畫面；
// 之後拼單標成已結帳，成員看得到、不能再加，發起人也不能再移一次
TEST(CartScreenTest, CreatorMovesGroupToCartOnceAndMembersSeeIt) {
    GroupCheckoutFixture fixture("foodpanda_group_checkout_move_test");
    ASSERT_NE(fixture.store, nullptr);
    fixture.createGroup(true);
    cart::registerCartFeatures(fixture.cartPath, fixture.groupPath, fixture.dir / "abandoned_meals.txt");

    const std::string moved = fixture.run(GROUP_CREATOR, ui::Feature::MergeOrder, "4\n0\n0\n");
    const std::size_t movedAt = moved.find("拼單餐點已移到你的購物車");
    ASSERT_NE(movedAt, std::string::npos);
    EXPECT_NE(moved.find("🧾 結帳明細"), std::string::npos);  // 移完直接進一般結帳畫面（成功訊息顯示在結帳畫面裡）
    EXPECT_NE(moved.find("已由發起人結帳", movedAt), std::string::npos);
    EXPECT_NE(common::readFile(fixture.groupPath).value_or("").find("C|" + fixture.code + "\n"), std::string::npos);
    const std::string carts = common::readFile(fixture.cartPath).value_or("");
    EXPECT_NE(carts.find(fixture.cartLine(*fixture.items[0], 2)), std::string::npos);  // 兩人各 1 份合併成 2 份

    // 發起人再進拼單：沒有移動選項，再按 4 也不會多移一次
    const std::string again = fixture.run(GROUP_CREATOR, ui::Feature::MergeOrder, "4\n0\n");
    EXPECT_EQ(countOf(again, " 移到我的購物車結帳"), 0u);
    EXPECT_EQ(common::readFile(fixture.cartPath).value_or(""), carts);
    // 發起人從首頁按結帳：走一般購物車結帳，不是拼單頁
    EXPECT_NE(fixture.run(GROUP_CREATOR, ui::Feature::PlaceOrder, "0\n").find("🧾 結帳明細"), std::string::npos);

    // 成員看得到狀態；想再加餐點會被擋下，拼單內容不變
    const std::string memberView = fixture.run(GROUP_MEMBER, ui::Feature::MergeOrder, "0\n");
    EXPECT_NE(memberView.find("這筆拼單已由發起人結帳"), std::string::npos);
    const std::string groupsBefore = common::readFile(fixture.groupPath).value_or("");
    const std::string added = fixture.run(GROUP_MEMBER, ui::Feature::Cart, "0\n",
                                          fixture.store->name + "｜" + fixture.items[1]->name);
    EXPECT_NE(added.find("這筆拼單已由發起人結帳，不能再加餐點"), std::string::npos);
    EXPECT_EQ(common::readFile(fixture.groupPath).value_or(""), groupsBefore);
}

// 成員的拼單頁沒有移動選項；發起人的空拼單按了只會提示，什麼都不改
TEST(CartScreenTest, OnlyCreatorWithItemsCanMoveGroupToCart) {
    GroupCheckoutFixture fixture("foodpanda_group_checkout_rules_test");
    ASSERT_NE(fixture.store, nullptr);
    fixture.createGroup(false);
    cart::registerCartFeatures(fixture.cartPath, fixture.groupPath, fixture.dir / "abandoned_meals.txt");

    const std::string member = fixture.run(GROUP_MEMBER, ui::Feature::MergeOrder, "0\n");
    EXPECT_EQ(countOf(member, " 移到我的購物車結帳"), 0u);
    EXPECT_EQ(countOf(member, "「移到我的購物車結帳」"), 1u);  // 黃字說明要由發起人按

    const std::string groupsBefore = common::readFile(fixture.groupPath).value_or("");
    const std::string empty = fixture.run(GROUP_CREATOR, ui::Feature::MergeOrder, "4\n0\n");
    EXPECT_EQ(countOf(empty, " 移到我的購物車結帳"), 2u);  // 按之前、按之後的畫面都有這個選項
    EXPECT_NE(empty.find("拼單裡還沒有餐點，不能結帳"), std::string::npos);
    EXPECT_EQ(empty.find("🧾 結帳明細"), std::string::npos);
    EXPECT_EQ(common::readFile(fixture.groupPath).value_or(""), groupsBefore);
    EXPECT_EQ(common::readFile(fixture.cartPath).value_or("").find("I|B12902001|"), std::string::npos);
}

// 兩個視窗：成員的視窗在發起人看著拼單頁時加了餐點，發起人按移動時先上鎖重讀，成員剛加的也一起移；
// 成員的視窗之後（一樣上鎖重讀）再加會被擋下。發起人購物車裡原本別家店的餐點照購物車規則留著
TEST(CartScreenTest, MovingGroupToCartWhileMemberAddsLosesAndDuplicatesNothing) {
    GroupCheckoutFixture fixture("foodpanda_group_checkout_two_windows_test");
    ASSERT_NE(fixture.store, nullptr);
    fixture.createGroup(true);
    const common::Store* otherStore = nullptr;
    const common::MenuItem* otherItem = nullptr;
    for (const common::Store& candidate : menu::catalog().stores()) {
        for (const common::MenuItem& item : candidate.items) {
            if (candidate.id != fixture.store->id && otherItem == nullptr && item.stock != 0) {
                otherStore = &candidate;
                otherItem = &item;
            }
        }
    }
    ASSERT_NE(otherItem, nullptr);
    std::ofstream(fixture.cartPath) << "CART|2\nI|B12902001|" << otherStore->id << '|' << otherItem->id << "|1\n";
    cart::registerCartFeatures(fixture.cartPath, fixture.groupPath, fixture.dir / "abandoned_meals.txt");
    account::setCurrentUser(GROUP_CREATOR);

    cart::GroupOrderStore memberWindow;
    std::string error;
    ASSERT_TRUE(memberWindow.load(fixture.groupPath, error)) << error;
    ASSERT_EQ(memberWindow.addItem("B12902002", fixture.store->id, fixture.items[1]->id, 3),
              cart::GroupOrderResult::Ok);
    ASSERT_TRUE(memberWindow.save());

    // 發起人的畫面已經開著（記憶體是舊資料），在這一頁按 4
    const std::string moved = fixture.run(GROUP_CREATOR, ui::Feature::MergeOrder, "4\n0\n0\n");
    ASSERT_NE(moved.find("拼單餐點已移到你的購物車"), std::string::npos);
    const std::string carts = common::readFile(fixture.cartPath).value_or("");
    EXPECT_NE(carts.find(fixture.cartLine(*fixture.items[0], 2)), std::string::npos);
    EXPECT_NE(carts.find(fixture.cartLine(*fixture.items[1], 3)), std::string::npos);
    EXPECT_NE(carts.find("I|B12902001|" + std::to_string(otherStore->id) + "|" + std::to_string(otherItem->id) + "|1"),
              std::string::npos);

    // 成員的視窗晚一步：上鎖重讀後再加，被擋下，檔案不變
    {
        const auto lock = common::FileLock::acquire(fixture.groupPath);
        ASSERT_TRUE(lock.has_value());
        memberWindow.reload();
        EXPECT_EQ(memberWindow.addItem("B12902002", fixture.store->id, fixture.items[0]->id, 1),
                  cart::GroupOrderResult::AlreadyCheckedOut);
    }
    const cart::GroupOrder* group = nullptr;
    cart::GroupOrderStore saved;
    ASSERT_TRUE(saved.load(fixture.groupPath, error)) << error;
    group = saved.find(fixture.code);
    ASSERT_NE(group, nullptr);
    EXPECT_TRUE(group->checkedOut);
    EXPECT_EQ(group->items.size(), 3u);
    for (const auto& entry : std::filesystem::directory_iterator(fixture.dir)) {
        const std::string name = entry.path().filename().string();
        EXPECT_EQ(name.find(".lock"), std::string::npos) << name;
        EXPECT_EQ(name.find(".tmp"), std::string::npos) << name;
    }
}

namespace {

const common::User RESALE_SELLER{"B12902001", "顧客甲", "資工系"};
const common::User RESALE_BUYER{"B12902002", "顧客乙", "資工系"};

std::string runFeature(const common::User& user, ui::Feature feature, const std::string& keys,
                       const std::string& selection = {}) {
    account::setCurrentUser(user);
    std::istringstream input(keys);
    std::ostringstream output;
    ui::Io io{input, output};
    ui::openFeature(io, feature, selection);
    return output.str();
}

// 甲今天訂了第一家店的第一個餐點（店家已接單）並刊登成棄單，乙買下放進購物車
void listAndReserveAbandonedMeal() {
    account::setCurrentUser(RESALE_SELLER);
    placeOrder(RESALE_SELLER.studentId, today(), 1, true);
    EXPECT_NE(runAbandonedScreen("1\n1\n1\n0\n").find("餐點已刊登"), std::string::npos);
    account::setCurrentUser(RESALE_BUYER);
    EXPECT_NE(runAbandonedScreen("1\n1\n0\n").find("加入購物車並保留"), std::string::npos);
}

int spentToday(const std::string& studentId) {
    customer_orders::SpendingSummary summary;
    std::string error;
    EXPECT_TRUE(customer_orders::orders().spendingSummary(studentId, schedule::nowTaipei(), summary, error)) << error;
    return summary.today;
}

}  // namespace

// 只買棄單：面交、不收運費和小費；不會再給原店家一張重做訂單，錢算進乙的消費、退給甲；
// 兩邊的訂單紀錄看得到（中英文）
TEST(CartScreenTest, BuyingOnlyAbandonedMealsIsAResaleWithoutStoreOrder) {
    AbandonedScreenFixture fixture("foodpanda_abandoned_resale_only_test");
    const common::Store& store = menu::catalog().stores().front();
    const common::MenuItem& item = store.items.front();
    const int price = cart::abandonedMealPrice(item.price);
    listAndReserveAbandonedMeal();

    // 小費不是 0 時不付款（選小費 10、現金付款），什麼都不記
    const std::string tipped = runFeature(RESALE_BUYER, ui::Feature::PlaceOrder, "1\n10\n3\n0\n");
    EXPECT_NE(tipped.find("只買棄單是面交，不收小費"), std::string::npos);
    EXPECT_TRUE(customer_orders::orders().resalesOf(RESALE_BUYER.studentId).empty());

    // 小費 0、現金付款
    const std::string paid = runFeature(RESALE_BUYER, ui::Feature::PlaceOrder, "1\n0\n3\n0\n");
    EXPECT_NE(paid.find("棄單餐點由原顧客親手面交"), std::string::npos);
    EXPECT_NE(paid.find("運費 $0"), std::string::npos);
    EXPECT_NE(paid.find("請在面交時把錢交給原顧客"), std::string::npos);
    EXPECT_EQ(customer_orders::orders().ofStore(store.id).size(), 1u);  // 只有甲原本那張，沒有 8 折重做訂單
    EXPECT_TRUE(customer_orders::orders().of(RESALE_BUYER.studentId).empty());
    ASSERT_EQ(customer_orders::orders().resalesOf(RESALE_BUYER.studentId).size(), 1u);
    EXPECT_EQ(customer_orders::orders().resalesOf(RESALE_BUYER.studentId).front()->amount, price);
    EXPECT_EQ(spentToday(RESALE_BUYER.studentId), price);
    EXPECT_EQ(spentToday(RESALE_SELLER.studentId), item.price - price);

    const std::string buyerHistory = runFeature(RESALE_BUYER, ui::Feature::OrderHistory, "0\n");
    EXPECT_NE(buyerHistory.find("購買棄單"), std::string::npos);
    EXPECT_NE(buyerHistory.find(item.name + "  $" + std::to_string(price) + "（面交）"), std::string::npos);
    const std::string sellerHistory = runFeature(RESALE_SELLER, ui::Feature::OrderHistory, "0\n");
    EXPECT_NE(sellerHistory.find("棄單已轉賣"), std::string::npos);
    EXPECT_NE(sellerHistory.find("退回 $" + std::to_string(price)), std::string::npos);
    ui::setLang(ui::Lang::En);
    EXPECT_NE(runFeature(RESALE_BUYER, ui::Feature::OrderHistory, "0\n").find("Bought abandoned meal"),
              std::string::npos);
    EXPECT_NE(runFeature(RESALE_SELLER, ui::Feature::OrderHistory, "0\n").find("Abandoned meal resold"),
              std::string::npos);
}

// 棄單和別家店的一般餐點一起結帳：一般餐點照原本外送、收運費，棄單照樣不進原店家的訂單
TEST(CartScreenTest, AbandonedMealWithRegularItemsOnlyDeliversRegularItems) {
    AbandonedScreenFixture fixture("foodpanda_abandoned_resale_mixed_test");
    const common::Store& store = menu::catalog().stores().front();
    const common::Store* other = nullptr;
    const common::MenuItem* otherItem = nullptr;
    for (const common::Store& candidate : menu::catalog().stores()) {
        for (const common::MenuItem& candidateItem : candidate.items) {
            if (candidate.id != store.id && otherItem == nullptr && candidateItem.stock != 0) {
                other = &candidate;
                otherItem = &candidateItem;
            }
        }
    }
    ASSERT_NE(otherItem, nullptr);
    ASSERT_LT(store.id, other->id);  // 結帳畫面店家照編號排：1 小費、2 第一家備註、3 第二家備註、4 現金
    listAndReserveAbandonedMeal();
    EXPECT_NE(runFeature(RESALE_BUYER, ui::Feature::Cart, "0\n", other->name + "｜" + otherItem->name).find("已加入購物車"),
              std::string::npos);

    runFeature(RESALE_BUYER, ui::Feature::PlaceOrder, "1\n0\n4\n0\n");
    EXPECT_EQ(customer_orders::orders().ofStore(store.id).size(), 1u);
    const std::vector<const customer_orders::OrderRecord*> mine = customer_orders::orders().of(RESALE_BUYER.studentId);
    ASSERT_EQ(mine.size(), 1u);
    ASSERT_EQ(mine.front()->stores.size(), 1u);
    const customer_orders::StoreOrder& delivered = mine.front()->stores.front();
    EXPECT_EQ(delivered.storeId, other->id);
    ASSERT_EQ(delivered.items.size(), 1u);
    EXPECT_EQ(delivered.items.front().itemId, otherItem->id);
    EXPECT_GT(delivered.deliveryFee, 0);
    EXPECT_EQ(mine.front()->totalPaid, otherItem->price + delivered.deliveryPayable);
    EXPECT_EQ(customer_orders::orders().resalesOf(RESALE_BUYER.studentId).size(), 1u);
    EXPECT_EQ(spentToday(RESALE_BUYER.studentId),
              otherItem->price + delivered.deliveryPayable + cart::abandonedMealPrice(store.items.front().price));
}

// 兩個顧客視窗搶同一份棄單：乙先買下，丙的視窗（手上是舊資料）上鎖重讀後再買會失敗
TEST(CartScreenTest, TwoWindowsCannotBuyTheSameAbandonedMeal) {
    AbandonedScreenFixture fixture("foodpanda_abandoned_resale_two_windows_test");
    account::setCurrentUser(RESALE_SELLER);
    placeOrder(RESALE_SELLER.studentId, today(), 1, true);
    EXPECT_NE(runAbandonedScreen("1\n1\n1\n0\n").find("餐點已刊登"), std::string::npos);

    cart::AbandonedMealStore otherWindow;
    std::string error;
    ASSERT_TRUE(otherWindow.load(fixture.dir / "abandoned_meals.txt", error)) << error;
    ASSERT_EQ(otherWindow.offers().size(), 1u);
    const int offerId = otherWindow.offers().front().id;

    account::setCurrentUser(RESALE_BUYER);
    EXPECT_NE(runAbandonedScreen("1\n1\n0\n").find("加入購物車並保留"), std::string::npos);
    {
        const auto lock = common::FileLock::acquire(fixture.dir / "abandoned_meals.txt");
        ASSERT_TRUE(lock.has_value());
        otherWindow.reload();
        EXPECT_EQ(otherWindow.purchase(offerId, "B12902003"), cart::AbandonedMealResult::NotAvailable);
    }
    cart::AbandonedMealStore saved;
    ASSERT_TRUE(saved.load(fixture.dir / "abandoned_meals.txt", error)) << error;
    EXPECT_EQ(saved.find(offerId)->buyerStudentId, RESALE_BUYER.studentId);
}

// 拼單已由發起人結帳：成員不再算在拼單中，點同一家店的餐點進自己的購物車、按結帳走自己的購物車；
// 拼單頁只剩退出（成員）／解散（發起人），沒有瀏覽菜單、管理餐點
TEST(CartScreenTest, CheckedOutGroupNoLongerTrapsMembers) {
    GroupCheckoutFixture fixture("foodpanda_group_checked_out_members_test");
    ASSERT_NE(fixture.store, nullptr);
    fixture.createGroup(true);
    cart::registerCartFeatures(fixture.cartPath, fixture.groupPath, fixture.dir / "abandoned_meals.txt");
    ASSERT_NE(fixture.run(GROUP_CREATOR, ui::Feature::MergeOrder, "4\n0\n0\n").find("拼單餐點已移到你的購物車"),
              std::string::npos);

    const std::string memberView = fixture.run(GROUP_MEMBER, ui::Feature::MergeOrder, "0\n");
    EXPECT_EQ(memberView.find("管理我的拼單餐點"), std::string::npos);
    EXPECT_EQ(memberView.find("」菜單／加入拼單餐點"), std::string::npos);
    EXPECT_NE(memberView.find(" 退出拼單"), std::string::npos);
    const std::string creatorView = fixture.run(GROUP_CREATOR, ui::Feature::MergeOrder, "0\n");
    EXPECT_EQ(creatorView.find("管理我的拼單餐點"), std::string::npos);
    EXPECT_NE(creatorView.find(" 解散拼單"), std::string::npos);

    const std::string groupsBefore = common::readFile(fixture.groupPath).value_or("");
    const std::string added = fixture.run(GROUP_MEMBER, ui::Feature::Cart, "0\n",
                                          fixture.store->name + "｜" + fixture.items[1]->name);
    EXPECT_NE(added.find("已改加入你自己的購物車"), std::string::npos);
    EXPECT_EQ(added.find("不能再加餐點， "), std::string::npos);  // 中文不會在逗號後多一個空白
    EXPECT_NE(common::readFile(fixture.cartPath).value_or("").find(
                  "I|B12902002|" + std::to_string(fixture.store->id) + "|" + std::to_string(fixture.items[1]->id) + "|1\n"),
              std::string::npos);
    EXPECT_EQ(common::readFile(fixture.groupPath).value_or(""), groupsBefore);

    const std::string checkout = fixture.run(GROUP_MEMBER, ui::Feature::PlaceOrder, "0\n");
    EXPECT_NE(checkout.find("🧾 結帳明細"), std::string::npos);
    EXPECT_EQ(checkout.find("👥 多人拼單"), std::string::npos);
}

// 只買棄單：不用選小費，小費固定 $0，結帳畫面直接按 3 現金付款就成立
TEST(CartScreenTest, AbandonedOnlyCheckoutSkipsTipStep) {
    AbandonedScreenFixture fixture("foodpanda_abandoned_skip_tip_test");
    listAndReserveAbandonedMeal();

    const std::string paid = runFeature(RESALE_BUYER, ui::Feature::PlaceOrder, "3\n0\n");
    EXPECT_NE(paid.find("小費：$0"), std::string::npos);
    EXPECT_EQ(paid.find("尚未選擇"), std::string::npos);
    EXPECT_NE(paid.find("請在面交時把錢交給原顧客"), std::string::npos);
    EXPECT_EQ(customer_orders::orders().resalesOf(RESALE_BUYER.studentId).size(), 1u);
}

// 英文模式的結帳畫面：免運優惠名稱也是英文
TEST(CartScreenTest, FreeShippingPromotionNameIsTranslated) {
    GroupCheckoutFixture fixture("foodpanda_free_shipping_english_test");
    ASSERT_NE(fixture.store, nullptr);
    const common::MenuItem& item = *fixture.items[0];
    ASSERT_GT(item.price, 0);
    std::ofstream(fixture.cartPath) << "CART|2\n" << fixture.cartLine(item, 179 / item.price + 1);
    cart::registerCartFeatures(fixture.cartPath, fixture.groupPath, fixture.dir / "abandoned_meals.txt");

    ui::setLang(ui::Lang::En);
    const std::string english = fixture.run(GROUP_CREATOR, ui::Feature::PlaceOrder, "0\n");
    EXPECT_NE(english.find("Promotion: Over $179: free delivery"), std::string::npos);
    EXPECT_EQ(english.find("免運"), std::string::npos);
    ui::setLang(ui::Lang::Zh);
    EXPECT_NE(fixture.run(GROUP_CREATOR, ui::Feature::PlaceOrder, "0\n").find("套用優惠：滿 $179 免運"),
              std::string::npos);
}
