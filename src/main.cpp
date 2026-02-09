#include <filesystem>
#include <iostream>
#include <string_view>

#include "core/app.h"

namespace {

void PrintUsage() {
    std::cout << "Usage: keep_sync [--config <path>] [--once] [--validate-config]" << std::endl;
}

}  // namespace

int main(int argc, char* argv[]) {
    keep_sync::AppOptions options;
    options.exe_path = std::filesystem::absolute(argv[0]).lexically_normal();

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--config") {
            if (i + 1 >= argc) {
                PrintUsage();
                return 1;
            }
            options.config_path = argv[++i];
        } else if (arg == "--once") {
            options.once = true;
        } else if (arg == "--validate-config") {
            options.validate_config_only = true;
        } else if (arg == "--help" || arg == "-h") {
            PrintUsage();
            return 0;
        } else {
            std::cerr << "Unknown option: " << arg << std::endl;
            PrintUsage();
            return 1;
        }
    }

    keep_sync::App app;
    return app.Run(options);
}

