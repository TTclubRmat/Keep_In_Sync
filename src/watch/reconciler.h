#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "config/config_types.h"

namespace keep_sync {

class Reconciler {
public:
    using EventCallback = std::function<void(const FileChangeEvent&)>;

    Reconciler() = default;
    ~Reconciler();

    Reconciler(const Reconciler&) = delete;
    Reconciler& operator=(const Reconciler&) = delete;

    void Start(std::vector<EffectiveRuleConfig> rules, std::chrono::seconds interval, EventCallback callback);
    void Stop();

private:
    struct EntryMeta {
        bool is_dir = false;
        std::filesystem::file_time_type mtime{};
        uintmax_t size = 0;
    };

    using Snapshot = std::unordered_map<std::string, EntryMeta>;

    Snapshot BuildSnapshot(const EffectiveRuleConfig& rule) const;
    void RunLoop();
    static bool IsModified(const EntryMeta& lhs, const EntryMeta& rhs);

    std::vector<EffectiveRuleConfig> rules_;
    std::chrono::seconds interval_{300};
    EventCallback callback_;
    std::unordered_map<std::string, Snapshot> last_snapshots_;
    std::atomic<bool> running_{false};
    std::thread worker_;
    std::mutex mutex_;
};

}  // namespace keep_sync

