#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "config/config_types.h"
#include "filter/debouncer.h"
#include "filter/ignore_matcher.h"
#include "sync/rule_matcher.h"
#include "sync/task_queue.h"
#include "watch/reconciler.h"
#include "watch/watch_service.h"

namespace keep_sync {

class SyncEngine {
public:
    SyncEngine();
    ~SyncEngine();

    SyncEngine(const SyncEngine&) = delete;
    SyncEngine& operator=(const SyncEngine&) = delete;

    bool Start(const GlobalConfig& global_config, std::vector<EffectiveRuleConfig> rules, bool once_mode);
    void Stop();
    bool Reconfigure(const GlobalConfig& global_config, std::vector<EffectiveRuleConfig> rules, bool once_mode);

private:
    void HandleIncomingEvent(const FileChangeEvent& event);
    void DispatchLoop();
    void DispatchEvent(const FileChangeEvent& event);
    void RunStartupFullScan();
    void EnqueueStartupTasksForRule(const EffectiveRuleConfig& rule);
    SyncTask BuildTask(const EffectiveRuleConfig& rule, const FileChangeEvent& event) const;
    bool ExecuteTask(SyncTask& task);
    bool WaitForDrain(std::chrono::seconds timeout);

    std::atomic<bool> running_{false};
    bool once_mode_{false};
    GlobalConfig global_config_{};
    std::vector<EffectiveRuleConfig> rules_;
    RuleMatcher matcher_;
    std::unordered_map<std::string, std::unique_ptr<TaskQueue>> queues_;
    std::unordered_map<std::string, std::unique_ptr<class TransferClient>> clients_;
    std::unordered_map<std::string, IgnoreMatcher> ignore_matchers_;
    std::unique_ptr<Debouncer> debouncer_;
    WatchService watch_service_;
    Reconciler reconciler_;
    std::thread dispatch_thread_;
    std::mutex mutex_;
};

}  // namespace keep_sync
