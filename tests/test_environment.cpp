// 所有測試共用的環境：整個測試程式開始前先切到空的暫存資料夾，
// 測試裡用相對路徑 data/... 讀寫的檔案都留在那裡，不會改到 repo 根目錄 Demo 要用的 data/
#include <filesystem>

#include <gtest/gtest.h>

namespace {

class TempWorkingDirectory : public ::testing::Environment {
public:
    void SetUp() override {
        old_ = std::filesystem::current_path();
        dir_ = std::filesystem::temp_directory_path() / "foodpanda_tests_working_dir";
        std::filesystem::remove_all(dir_);
        std::filesystem::create_directories(dir_);
        std::filesystem::current_path(dir_);
    }

    void TearDown() override {
        std::filesystem::current_path(old_);
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }

private:
    std::filesystem::path old_;
    std::filesystem::path dir_;
};

// gtest 會接手這個物件，結束時自己 delete
[[maybe_unused]] ::testing::Environment* const ENVIRONMENT =
    ::testing::AddGlobalTestEnvironment(new TempWorkingDirectory);

}  // namespace
