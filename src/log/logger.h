#pragma once

#include <memory>
#include <string>

#include "spdlog/logger.h"

namespace keep_sync {

void InitLogger(const std::string& log_file, const std::string& level);
void ShutdownLogger();
std::shared_ptr<spdlog::logger> GetLogger();

}  // namespace keep_sync
