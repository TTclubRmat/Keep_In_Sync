#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include <efsw/efsw.hpp>

#include "config/config_types.h"

namespace keep_sync {

class WatchService {
public:
    using EventCallback = std::function<void(const FileChangeEvent&)>;

    WatchService();
    ~WatchService();

    WatchService(const WatchService&) = delete;
    WatchService& operator=(const WatchService&) = delete;

    bool Start(const std::vector<EffectiveRuleConfig>& rules, EventCallback callback);
    void Stop();

private:
    class Listener;

    std::unique_ptr<efsw::FileWatcher> watcher_;
    std::unique_ptr<Listener> listener_;
    std::unordered_map<efsw::WatchID, std::filesystem::path> watch_roots_;
    std::mutex mutex_;
    std::atomic<bool> running_{false};
};

}  // namespace keep_sync
