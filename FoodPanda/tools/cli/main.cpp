#include "RestaurantBrowser.h"
#include "DisplayFoodPanda.h"
#include "GetFoodPandaData.h"
#include <iostream>
#include <sstream>
#include <stdexcept>

int main(){
    const auto data = getFoodPandaData();
    RestaurantBrowser browser(data, 5);
    std::string message = "Welcome! Ratings use 0..50 (45 means 4.5).";
    while (true){
        // Clear the screen and move the cursor to the top-left, as in HW3.
        std::cout << "\033[2J\033[H";
        displayFoodPanda(browser, message);
        std::string line, command, arg, extra;
        if (!std::getline(std::cin, line)) break;
        std::istringstream input(line);
        input >> command;
        auto end = [&]{ if (input >> extra) throw std::invalid_argument("Unexpected argument"); };
        try {
            if (command == "q"){ end(); std::cout << "Bye!\n"; break; }
            if (command == "n"){ end(); browser.nextPage(); }
            else if (command == "p"){ end(); browser.prevPage(); }
            else if (command == "clear"){ end(); browser.clearFilters(); }
            else if (command == "fee" || command == "rating"){
                int value;
                if (!(input >> value)) throw std::invalid_argument("Expected integer");
                end();
                if (command == "fee") browser.setMaxDeliveryFee(value);
                else browser.setMinRating(value);
            } else if (command == "sort"){
                input >> arg; end();
                if (arg == "id") browser.setSortMode(SortMode::IdAscending);
                else if (arg == "fee") browser.setSortMode(SortMode::DeliveryFeeAscending);
                else if (arg == "rating") browser.setSortMode(SortMode::RatingDescending);
                else throw std::invalid_argument("Use id, fee, or rating");
            } else if (command == "update"){
                int id, fee, rating;
                if (!(input >> id >> fee >> rating)) throw std::invalid_argument("Expected ID FEE RATING");
                end();
                message = browser.updateRestaurant(id, fee, rating) ? "Updated." : "ID not found.";
                continue;
            } else throw std::invalid_argument("Unknown command");
            message = "OK";
        } catch (const std::exception& e){ message = std::string("Error: ") + e.what(); }
    }
}
