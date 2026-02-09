#include "config/config_loader.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ini.h"

namespace keep_sync {

namespace {

struct ParseContext {
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> sections;
    std::vector<std::string> section_order;
};

std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool ParseInt(const std::string& value, int default_value, int* output) {
    if (value.empty()) {
        *output = default_value;
        return true;
    }
    int parsed = default_value;
    auto begin = value.data();
    auto end = value.data() + value.size();
    const auto result = std::from_chars(begin, end, parsed);
    if (result.ec != std::errc() || result.ptr != end) {
        *output = default_value;
        return false;
    }
    *output = parsed;
    return true;
}

bool ParseProtocol(const std::string& value, Protocol* protocol) {
    const auto lowered = Lower(value);
    if (lowered == "ftp") {
        *protocol = Protocol::Ftp;
        return true;
    }
    if (lowered == "sftp") {
        *protocol = Protocol::Sftp;
        return true;
    }
    return false;
}

bool ParseMatchPolicy(const std::string& value, MatchPolicy* policy) {
    const auto lowered = Lower(value);
    if (lowered == "fanout") {
        *policy = MatchPolicy::Fanout;
        return true;
    }
    if (lowered == "first_match") {
        *policy = MatchPolicy::FirstMatch;
        return true;
    }
    if (lowered == "longest_prefix") {
        *policy = MatchPolicy::LongestPrefix;
        return true;
    }
    return false;
}

bool ParseStartupMode(const std::string& value, StartupMode* mode) {
    const auto lowered = Lower(value);
    if (lowered == "watch_only") {
        *mode = StartupMode::WatchOnly;
        return true;
    }
    if (lowered == "inherit") {
        *mode = StartupMode::Inherit;
        return true;
    }
    if (lowered == "full_scan") {
        *mode = StartupMode::FullScan;
        return true;
    }
    return false;
}

std::filesystem::path ResolveLocalRoot(const std::string& configured_path) {
    std::filesystem::path path(configured_path);
    if (path.is_relative()) {
        path = std::filesystem::absolute(path);
    }
    return path.lexically_normal();
}

int IniHandler(void* user, const char* section, const char* name, const char* value) {
    auto* context = static_cast<ParseContext*>(user);
    const auto section_name = std::string(section);
    if (!context->sections.contains(section_name)) {
        context->section_order.push_back(section_name);
    }
    context->sections[section_name][name] = value == nullptr ? "" : value;
    return 1;
}

void ApplyGlobalSettings(const std::unordered_map<std::string, std::string>& global_section, AppConfig* config,
                         std::vector<std::string>* errors) {
    auto& global = config->global;
    for (const auto& [key, value] : global_section) {
        const auto normalized_key = Lower(key);
        if (normalized_key == "config_hot_reload") {
            global.config_hot_reload = ParseBool(value, global.config_hot_reload);
        } else if (normalized_key == "match_policy") {
            MatchPolicy parsed = global.match_policy;
            if (!ParseMatchPolicy(value, &parsed)) {
                errors->push_back("Invalid global.match_policy: " + value);
            } else {
                global.match_policy = parsed;
            }
        } else if (normalized_key == "reconcile_interval_sec") {
            ParseInt(value, global.reconcile_interval_sec, &global.reconcile_interval_sec);
        } else if (normalized_key == "debounce_ms") {
            ParseInt(value, global.debounce_ms, &global.debounce_ms);
        } else if (normalized_key == "retry_max") {
            ParseInt(value, global.retry_max, &global.retry_max);
        } else if (normalized_key == "retry_base_ms") {
            ParseInt(value, global.retry_base_ms, &global.retry_base_ms);
        } else if (normalized_key == "log_file") {
            global.log_file = value;
        } else if (normalized_key == "log_level") {
            global.log_level = Lower(value);
        } else if (normalized_key == "ignore_dirs") {
            global.ignore_dirs = SplitCsv(value);
        } else if (normalized_key == "ignore_files") {
            global.ignore_files = SplitCsv(value);
        } else if (normalized_key == "recycle_dir") {
            global.recycle_dir = value;
        } else if (normalized_key == "startup_mode") {
            StartupMode parsed = global.startup_mode;
            if (!ParseStartupMode(value, &parsed)) {
                errors->push_back("Invalid global.startup_mode: " + value);
            } else {
                global.startup_mode = parsed;
            }
        } else if (normalized_key == "startup_prune_remote") {
            global.startup_prune_remote = ParseBool(value, global.startup_prune_remote);
        }
    }
}

SyncRuleConfig ParseRule(const std::string& section_name,
                         const std::unordered_map<std::string, std::string>& section_values,
                         std::vector<std::string>* errors) {
    SyncRuleConfig rule;
    constexpr std::string_view prefix = "sync.";
    rule.rule_id = section_name.substr(prefix.size());

    for (const auto& [key, value] : section_values) {
        const auto normalized_key = Lower(key);
        if (normalized_key == "enabled") {
            rule.enabled = ParseBool(value, rule.enabled);
        } else if (normalized_key == "local_root") {
            rule.local_root = ResolveLocalRoot(value);
        } else if (normalized_key == "protocol") {
            Protocol parsed = rule.protocol;
            if (!ParseProtocol(value, &parsed)) {
                errors->push_back(section_name + " invalid protocol: " + value);
            } else {
                rule.protocol = parsed;
            }
        } else if (normalized_key == "host") {
            rule.host = value;
        } else if (normalized_key == "port") {
            ParseInt(value, 0, &rule.port);
        } else if (normalized_key == "username") {
            rule.username = value;
        } else if (normalized_key == "password") {
            rule.password = value;
        } else if (normalized_key == "remote_root") {
            rule.remote_root = value;
        } else if (normalized_key == "passive_mode") {
            rule.passive_mode = ParseBool(value, rule.passive_mode);
        } else if (normalized_key == "timeout_sec") {
            ParseInt(value, rule.timeout_sec, &rule.timeout_sec);
        } else if (normalized_key == "ignore_dirs") {
            rule.ignore_dirs = SplitCsv(value);
        } else if (normalized_key == "ignore_files") {
            rule.ignore_files = SplitCsv(value);
        } else if (normalized_key == "recycle_dir") {
            rule.recycle_dir = value;
        } else if (normalized_key == "startup_mode") {
            StartupMode parsed = rule.startup_mode;
            if (!ParseStartupMode(value, &parsed)) {
                errors->push_back(section_name + " invalid startup_mode: " + value);
            } else {
                rule.startup_mode = parsed;
            }
        }
    }
    if (rule.port == 0) {
        rule.port = rule.protocol == Protocol::Sftp ? 22 : 21;
    }
    return rule;
}

}  // namespace

ConfigLoadResult LoadConfigFromIni(const std::filesystem::path& config_path,
                                   const std::filesystem::path& exe_dir) {
    ConfigLoadResult result;
    result.config.config_path = std::filesystem::absolute(config_path).lexically_normal();
    result.config.config_dir = result.config.config_path.parent_path();
    result.config.global.log_file = (exe_dir / "keep_sync.log").string();

    ParseContext context;
    const auto parse_result = ini_parse(result.config.config_path.string().c_str(), IniHandler, &context);
    if (parse_result < 0) {
        result.errors.push_back("Failed to open INI file: " + result.config.config_path.string());
        return result;
    }
    if (parse_result > 0) {
        result.errors.push_back("INI parse error near line " + std::to_string(parse_result));
        return result;
    }

    auto global_it = context.sections.find("global");
    if (global_it != context.sections.end()) {
        ApplyGlobalSettings(global_it->second, &result.config, &result.errors);
    }

    for (const auto& section_name : context.section_order) {
        if (section_name.rfind("sync.", 0) != 0) {
            continue;
        }
        const auto& section_values = context.sections[section_name];
        auto rule = ParseRule(section_name, section_values, &result.errors);
        if (!rule.enabled) {
            continue;
        }
        result.config.rules.push_back(rule);
    }

    if (!result.errors.empty()) {
        return result;
    }
    const std::filesystem::path log_path(result.config.global.log_file);
    if (log_path.is_relative()) {
        result.config.global.log_file = (result.config.config_dir / log_path).lexically_normal().string();
    }

    result.ok = true;
    return result;
}

std::vector<EffectiveRuleConfig> ResolveEffectiveRules(const AppConfig& config) {
    std::vector<EffectiveRuleConfig> rules;
    rules.reserve(config.rules.size());

    for (const auto& rule : config.rules) {
        EffectiveRuleConfig effective;
        effective.rule_id = rule.rule_id;
        effective.local_root = rule.local_root;
        effective.protocol = rule.protocol;
        effective.host = rule.host;
        effective.port = rule.port == 0 ? (rule.protocol == Protocol::Sftp ? 22 : 21) : rule.port;
        effective.username = rule.username;
        effective.password = rule.password;
        effective.remote_root = rule.remote_root.empty() ? "/" : rule.remote_root;
        effective.passive_mode = rule.passive_mode;
        effective.timeout_sec = rule.timeout_sec;
        effective.ignore_dirs = config.global.ignore_dirs;
        effective.ignore_dirs.insert(effective.ignore_dirs.end(), rule.ignore_dirs.begin(), rule.ignore_dirs.end());
        effective.ignore_files = config.global.ignore_files;
        effective.ignore_files.insert(effective.ignore_files.end(), rule.ignore_files.begin(), rule.ignore_files.end());
        effective.recycle_dir = rule.recycle_dir.has_value() ? *rule.recycle_dir : config.global.recycle_dir;
        effective.startup_mode =
            (rule.startup_mode == StartupMode::Inherit) ? config.global.startup_mode : rule.startup_mode;

        if (effective.local_root.is_relative()) {
            effective.local_root = ResolveLocalRoot(effective.local_root.string());
        }
        rules.push_back(std::move(effective));
    }
    return rules;
}

}  // namespace keep_sync
