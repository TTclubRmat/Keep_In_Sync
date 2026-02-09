#pragma once

#include <string>
#include <vector>

#include "config/config_types.h"

namespace keep_sync {

struct ValidationResult {
    bool ok = false;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
};

ValidationResult ValidateConfig(const AppConfig& config);

}  // namespace keep_sync

