#pragma once

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace keep_sync {

enum class Protocol {
    Ftp,
    Sftp
};

enum class MatchPolicy {
    Fanout,
    FirstMatch,
    LongestPrefix
};

enum class StartupMode {
    Inherit,
    FullScan,
    WatchOnly
};

enum class EventType {
    FileCreate,
    FileModify,
    FileDelete,
    DirCreate,
    DirDelete
};

enum class TaskOperation {
    UploadOverwrite,
    Mkdir,
    RecycleMove
};

struct GlobalConfig {
    bool config_hot_reload = true;
    MatchPolicy match_policy = MatchPolicy::Fanout;
    int reconcile_interval_sec = 300;
    int debounce_ms = 300;
    int retry_max = 5;
    int retry_base_ms = 1000;
    std::string log_file = "keep_sync.log";
    std::string log_level = "info";
    std::vector<std::string> ignore_dirs;
    std::vector<std::string> ignore_files;
    std::string recycle_dir = "/.keep_sync_trash";
    StartupMode startup_mode = StartupMode::FullScan;
    bool startup_prune_remote = false;
};

struct SyncRuleConfig {
    std::string rule_id;
    bool enabled = true;
    std::filesystem::path local_root;
    Protocol protocol = Protocol::Ftp;
    std::string host;
    int port = 0;
    std::string username;
    std::string password;
    std::string remote_root = "/";
    bool passive_mode = true;
    int timeout_sec = 30;
    std::vector<std::string> ignore_dirs;
    std::vector<std::string> ignore_files;
    std::optional<std::string> recycle_dir;
    StartupMode startup_mode = StartupMode::Inherit;
};

struct EffectiveRuleConfig {
    std::string rule_id;
    std::filesystem::path local_root;
    Protocol protocol = Protocol::Ftp;
    std::string host;
    int port = 0;
    std::string username;
    std::string password;
    std::string remote_root = "/";
    bool passive_mode = true;
    int timeout_sec = 30;
    std::vector<std::string> ignore_dirs;
    std::vector<std::string> ignore_files;
    std::string recycle_dir = "/.keep_sync_trash";
    StartupMode startup_mode = StartupMode::FullScan;
};

struct RetryState {
    int attempt = 0;
    int max_retries = 5;
    int base_delay_ms = 1000;
};

struct FileChangeEvent {
    std::filesystem::path absolute_path;
    EventType type = EventType::FileModify;
    std::chrono::system_clock::time_point timestamp = std::chrono::system_clock::now();
};

struct SyncTask {
    std::string rule_id;
    std::filesystem::path local_root;
    std::filesystem::path absolute_path;
    std::string relative_path;
    std::string remote_path;
    std::string recycle_target_path;
    TaskOperation op = TaskOperation::UploadOverwrite;
    RetryState retry;
};

struct AppConfig {
    std::filesystem::path config_path;
    std::filesystem::path config_dir;
    GlobalConfig global;
    std::vector<SyncRuleConfig> rules;
};

std::string ToString(Protocol value);
std::string ToString(MatchPolicy value);
std::string ToString(StartupMode value);
std::string ToString(EventType value);
std::string ToString(TaskOperation value);

bool ParseBool(const std::string& value, bool default_value);
std::vector<std::string> SplitCsv(const std::string& value);

}  // namespace keep_sync

