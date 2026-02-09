#include "log/logger.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "spdlog/logger.h"
#include "spdlog/sinks/basic_file_sink.h"
#include "spdlog/sinks/stdout_color_sinks.h"
#include "spdlog/spdlog.h"

namespace keep_sync {

namespace {

std::shared_ptr<spdlog::logger> g_logger;
std::mutex g_logger_mutex;

spdlog::level::level_enum ParseLevel(std::string level) {
    std::transform(level.begin(), level.end(), level.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (level == "trace") {
        return spdlog::level::trace;
    }
    if (level == "debug") {
        return spdlog::level::debug;
    }
    if (level == "warn") {
        return spdlog::level::warn;
    }
    if (level == "error") {
        return spdlog::level::err;
    }
    if (level == "critical") {
        return spdlog::level::critical;
    }
    return spdlog::level::info;
}

}  // namespace

void InitLogger(const std::string& log_file, const std::string& level) {
    std::scoped_lock lock(g_logger_mutex);
    if (g_logger) {
        return;
    }

    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    auto file_sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(log_file, true);
    std::vector<spdlog::sink_ptr> sinks{console_sink, file_sink};
    g_logger = std::make_shared<spdlog::logger>("keep_sync", sinks.begin(), sinks.end());
    g_logger->set_level(ParseLevel(level));
    g_logger->set_pattern(
        "%Y-%m-%d %H:%M:%S.%e level=%^%l%$ thread=%t msg=%v");
    spdlog::register_logger(g_logger);
}

void ShutdownLogger() {
    std::scoped_lock lock(g_logger_mutex);
    if (g_logger) {
        spdlog::drop(g_logger->name());
        g_logger.reset();
    }
}

std::shared_ptr<spdlog::logger> GetLogger() {
    std::scoped_lock lock(g_logger_mutex);
    return g_logger ? g_logger : spdlog::default_logger();
}

}  // namespace keep_sync
