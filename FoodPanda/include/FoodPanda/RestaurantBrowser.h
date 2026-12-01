#pragma once
#include <string>
#include <vector>

struct Restaurant {
    int id;           // Positive, unique ID
    std::string name; // Preserved exactly; no length restriction
    int deliveryFee;  // >= 0
    int rating;       // 0..50 represents 0.0..5.0
};
enum class SortMode { IdAscending, DeliveryFeeAscending, RatingDescending };

// Provided interface: DO NOT MODIFY. Implement RestaurantBrowser.cpp.
class RestaurantBrowser {
  public:
    RestaurantBrowser(const std::vector<Restaurant> &restaurants, int pageSize = 5);
    void setMaxDeliveryFee(int fee);
    void setMinRating(int rating);
    void clearFilters();
    void setSortMode(SortMode mode);
    bool updateRestaurant(int id, int deliveryFee, int rating);
    void nextPage();
    void prevPage();
    int getCurrentPage() const {
        return page_;
    }
    int getPageSize() const {
        return pageSize_;
    }
    int getMaxDeliveryFee() const {
        return maxDeliveryFee_;
    } // -1: disabled
    int getMinRating() const {
        return minRating_;
    } // -1: disabled
    SortMode getSortMode() const {
        return sortMode_;
    }
    int getTotalPages() const;
    std::vector<Restaurant> getCurrentItems() const;

  private:
    std::vector<Restaurant> restaurants_;
    int pageSize_;
    int page_ = 1;
    int maxDeliveryFee_ = -1;
    int minRating_ = -1;
    SortMode sortMode_ = SortMode::IdAscending;
    std::vector<Restaurant> getFilteredAndSorted() const;
};
