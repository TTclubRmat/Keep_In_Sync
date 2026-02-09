#include "core/app.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <thread>
#include <utility>

#include "config/config_loader.h"
#include "config/config_validator.h"
#include "log/logger.h"
#include "sync/sync_engine.h"

namespace keep_sync {

namespace {

std::atomic<bool> g_stop_requested{false};

void SignalHandler(int) {
    g_stop_requested = true;
}

void RegisterSignalHandlers() {
    std::signal(SIGINT, SignalHandler);
    std::signal(SIGTERM, SignalHandler);
}

std::filesystem::path ResolveDefaultConfigPath(const std::filesystem::path& exe_path) {
    const auto exe_dir = exe_path.parent_path();
    return (exe_dir / "keep_sync.ini").lexically_normal();
}

std::filesystem::path ResolveConfiguredPath(const AppOptions& options) {
    if (!options.config_path.empty()) {
        return std::filesystem::absolute(options.config_path).lexically_normal();
    }
    return ResolveDefaultConfigPath(options.exe_path);
}

void PrintValidationResult(const ValidationResult& validation) {
    if (validation.ok) {
        std::cout << "Config validation succeeded." << std::endl;
    } else {
        std::cout << "Config validation failed." << std::endl;
    }
    for (const auto& warning : validation.warnings) {
        std::cout << "warning: " << warning << std::endl;
    }
    for (const auto& error : validation.errors) {
        std::cout << "error: " << error << std::endl;
    }
}

}  // namespace

int App::Run(const AppOptions& options) {
    RegisterSignalHandlers();
    const auto config_path = ResolveConfiguredPath(options);
    const auto exe_dir = options.exe_path.parent_path();

    auto load_result = LoadConfigFromIni(config_path, exe_dir);
    if (!load_result.ok) {
        for (const auto& error : load_result.errors) {
            std::cerr << error << std::endl;
        }
        return 1;
    }

    auto validation = ValidateConfig(load_result.config);
    if (options.validate_config_only) {
        PrintValidationResult(validation);
        return validation.ok ? 0 : 2;
    }
    if (!validation.ok) {
        PrintValidationResult(validation);
        return 2;
    }

    InitLogger(load_result.config.global.log_file, load_result.config.global.log_level);
    auto logger = GetLogger();
    logger->info("app status=starting config_path={} rule_count={}", config_path.string(), load_result.config.rules.size());

    SyncEngine engine;
    auto effective_rules = ResolveEffectiveRules(load_result.config);
    if (!engine.Start(load_result.config.global, effective_rules, options.once)) {
        logger->error("app status=error message=failed_to_start_sync_engine");
        ShutdownLogger();
        return 1;
    }
    if (options.once) {
        logger->info("app status=done mode=once");
        ShutdownLogger();
        return 0;
    }

    auto config_mtime = std::filesystem::file_time_type::min();
    std::error_code ec;
    config_mtime = std::filesystem::last_write_time(config_path, ec);
    while (!g_stop_requested) {
        std::this_thread::sleep_for(std::chrono::seconds(2));

        if (!load_result.config.global.config_hot_reload) {
            continue;
        }
        const auto current_mtime = std::filesystem::last_write_time(config_path, ec);
        if (ec || current_mtime <= config_mtime) {
            continue;
        }
        config_mtime = current_mtime;
        logger->info("config status=changed action=reload");

        auto new_load = LoadConfigFromIni(config_path, exe_dir);
        if (!new_load.ok) {
            for (const auto& error : new_load.errors) {
                logger->error("config status=reload_failed error={}", error);
            }
            continue;
        }
        auto new_validation = ValidateConfig(new_load.config);
        if (!new_validation.ok) {
            for (const auto& error : new_validation.errors) {
                logger->error("config status=reload_failed error={}", error);
            }
            continue;
        }

        auto new_effective = ResolveEffectiveRules(new_load.config);
        if (engine.Reconfigure(new_load.config.global, new_effective, false)) {
            load_result = std::move(new_load);
            logger->info("config status=reloaded rule_count={}", load_result.config.rules.size());
        } else {
            logger->error("config status=reload_failed message=engine_reconfigure_failed");
        }
    }

    logger->info("app status=stopping");
    engine.Stop();
    ShutdownLogger();
    return 0;
}

}  // namespace keep_sync
