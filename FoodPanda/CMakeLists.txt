cmake_minimum_required(VERSION 3.16)
project(FoodPandaHW4 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(Core STATIC
    lib/Core/RestaurantBrowser.cpp
    lib/Core/DisplayFoodPanda.cpp
    lib/Core/GetFoodPandaData.cpp
)
target_include_directories(Core
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include/FoodPanda
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/lib/Core
)

add_executable(main tools/cli/main.cpp)
target_include_directories(main PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/lib/Core)
target_link_libraries(main PRIVATE Core)
