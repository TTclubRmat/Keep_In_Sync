#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "config/config_types.h"

namespace keep_sync {

struct ConfigLoadResult {
    bool ok = false;
    AppConfig config;
    std::vector<std::string> errors;
};

ConfigLoadResult LoadConfigFromIni(const std::filesystem::path& config_path,
                                   const std::filesystem::path& exe_dir);

std::vector<EffectiveRuleConfig> ResolveEffectiveRules(const AppConfig& config);

}  // namespace keep_sync

