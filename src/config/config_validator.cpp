#include "config/config_validator.h"

#include <filesystem>
#include <unordered_set>

namespace keep_sync {

namespace {

bool IsValidStartupMode(StartupMode mode) {
    return mode == StartupMode::FullScan || mode == StartupMode::WatchOnly || mode == StartupMode::Inherit;
}

}  // namespace

ValidationResult ValidateConfig(const AppConfig& config) {
    ValidationResult result;

    if (config.rules.empty()) {
        result.errors.emplace_back("No enabled sync.* rules found.");
    }

    std::unordered_set<std::string> seen_ids;
    for (const auto& rule : config.rules) {
        if (rule.rule_id.empty()) {
            result.errors.emplace_back("Found sync rule with empty rule_id.");
        }
        if (!seen_ids.insert(rule.rule_id).second) {
            result.errors.emplace_back("Duplicate rule_id: " + rule.rule_id);
        }
        if (rule.local_root.empty()) {
            result.errors.emplace_back("sync." + rule.rule_id + " local_root is required.");
        }
        if (rule.host.empty()) {
            result.errors.emplace_back("sync." + rule.rule_id + " host is required.");
        }
        if (rule.username.empty()) {
            result.errors.emplace_back("sync." + rule.rule_id + " username is required.");
        }
        if (rule.password.empty()) {
            result.errors.emplace_back("sync." + rule.rule_id + " password is required.");
        }
        if (rule.port <= 0 || rule.port > 65535) {
            result.errors.emplace_back("sync." + rule.rule_id + " port out of range.");
        }
        if (!IsValidStartupMode(rule.startup_mode)) {
            result.errors.emplace_back("sync." + rule.rule_id + " startup_mode is invalid.");
        }
        if (!rule.local_root.empty() && !std::filesystem::exists(rule.local_root)) {
            result.warnings.emplace_back("sync." + rule.rule_id + " local_root does not exist: " +
                                         rule.local_root.string());
        }
    }

    if (config.global.reconcile_interval_sec <= 0) {
        result.errors.emplace_back("global.reconcile_interval_sec must be > 0.");
    }
    if (config.global.debounce_ms < 0) {
        result.errors.emplace_back("global.debounce_ms must be >= 0.");
    }
    if (config.global.retry_max < 0) {
        result.errors.emplace_back("global.retry_max must be >= 0.");
    }
    if (config.global.retry_base_ms <= 0) {
        result.errors.emplace_back("global.retry_base_ms must be > 0.");
    }

    result.ok = result.errors.empty();
    return result;
}

}  // namespace keep_sync

