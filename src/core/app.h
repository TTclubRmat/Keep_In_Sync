#pragma once

#include <filesystem>

namespace keep_sync {

struct AppOptions {
    std::filesystem::path exe_path;
    std::filesystem::path config_path;
    bool once = false;
    bool validate_config_only = false;
};

class App {
public:
    int Run(const AppOptions& options);
};

}  // namespace keep_sync

