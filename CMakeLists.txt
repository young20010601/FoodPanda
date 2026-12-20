# 本機開發用的 CMake 設定，只是輔助。
# 正式編譯指令以 AGENTS.md「編譯與測試」那節的 g++ 指令為準，這裡的選項要跟它保持一致。
cmake_minimum_required(VERSION 3.20)
project(FoodPanda LANGUAGES CXX)

# 對應 -std=c++23；關掉 GNU 擴充，避免變成 -std=gnu++23
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 跟正式指令一樣的警告選項
add_compile_options(-Wall -Wextra -pedantic-errors)

# 對應 src/*/*.cpp：所有模組資料夾裡的 .cpp，新增模組不用改這個檔
file(GLOB MODULE_SOURCES CONFIGURE_DEPENDS src/*/*.cpp)

# 模組程式只編一次，產品和測試共用
add_library(food_modules OBJECT ${MODULE_SOURCES})
target_include_directories(food_modules PUBLIC src)

# 產品執行檔：不連結 gtest
add_executable(food_order src/main.cpp)
target_link_libraries(food_order PRIVATE food_modules)

# 測試：有裝 gtest 才建置；沒裝也能編譯產品
find_package(GTest QUIET)
if(TARGET GTest::gtest_main)
    enable_testing()
    file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
    add_executable(run_tests ${TEST_SOURCES})
    target_link_libraries(run_tests PRIVATE food_modules GTest::gtest_main)
    # 在 repo 根目錄執行測試，跟正式流程一樣；tests/test_environment.cpp 會先切到暫存資料夾，不會改到 data/
    add_test(NAME run_tests COMMAND run_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
else()
    message(STATUS "找不到 gtest，只建置產品 food_order，跳過 run_tests")
endif()
