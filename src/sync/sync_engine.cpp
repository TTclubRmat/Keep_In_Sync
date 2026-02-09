#include "sync/sync_engine.h"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <system_error>
#include <thread>

#include "log/logger.h"
#include "transfer/transfer_client.h"

namespace keep_sync {

namespace {

std::string ToGenericPath(const std::filesystem::path& path) {
    return path.generic_string();
}

std::string TimestampUtcForPath() {
    const auto now = std::chrono::system_clock::now();
    const auto time = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &time);
#else
    gmtime_r(&time, &tm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y%m%dT%H%M%SZ");
    return oss.str();
}

TaskOperation EventToOp(EventType type) {
    if (type == EventType::DirCreate) {
        return TaskOperation::Mkdir;
    }
    if (type == EventType::FileDelete || type == EventType::DirDelete) {
        return TaskOperation::RecycleMove;
    }
    return TaskOperation::UploadOverwrite;
}

}  // namespace

SyncEngine::SyncEngine() = default;

SyncEngine::~SyncEngine() {
    Stop();
}

bool SyncEngine::Start(const GlobalConfig& global_config, std::vector<EffectiveRuleConfig> rules, bool once_mode) {
    Stop();
    if (rules.empty()) {
        return false;
    }

    global_config_ = global_config;
    rules_ = std::move(rules);
    once_mode_ = once_mode;
    matcher_.Update(global_config_.match_policy, rules_);
    debouncer_ = std::make_unique<Debouncer>(std::chrono::milliseconds(global_config_.debounce_ms));

    queues_.clear();
    clients_.clear();
    ignore_matchers_.clear();
    for (const auto& rule : rules_) {
        ignore_matchers_.emplace(rule.rule_id, IgnoreMatcher(rule.ignore_dirs, rule.ignore_files));
        auto queue = std::make_unique<TaskQueue>("queue-" + rule.rule_id);
        queue->Start([this](SyncTask& task) { return ExecuteTask(task); });
        queues_.emplace(rule.rule_id, std::move(queue));
        clients_.emplace(rule.rule_id, CreateTransferClient(rule));
    }

    running_ = true;
    dispatch_thread_ = std::thread([this] { DispatchLoop(); });

    RunStartupFullScan();
    if (global_config_.startup_prune_remote) {
        auto logger = GetLogger();
        logger->warn("startup_prune_remote=true is not implemented in this version; no remote pruning will be done.");
    }
    if (!WaitForDrain(std::chrono::seconds(60))) {
        auto logger = GetLogger();
        logger->warn("startup status=warn message=initial_sync_not_drained_within_timeout");
    }
    if (once_mode_) {
        Stop();
        return true;
    }

    watch_service_.Start(rules_, [this](const FileChangeEvent& event) { HandleIncomingEvent(event); });
    reconciler_.Start(rules_, std::chrono::seconds(global_config_.reconcile_interval_sec),
                      [this](const FileChangeEvent& event) { HandleIncomingEvent(event); });
    return true;
}

void SyncEngine::Stop() {
    if (!running_) {
        return;
    }
    running_ = false;

    watch_service_.Stop();
    reconciler_.Stop();
    if (dispatch_thread_.joinable()) {
        dispatch_thread_.join();
    }
    if (debouncer_) {
        for (const auto& event : debouncer_->DrainAll()) {
            DispatchEvent(event);
        }
    }

    for (auto& [_, queue] : queues_) {
        queue->Stop();
    }
    queues_.clear();
    clients_.clear();
    ignore_matchers_.clear();
}

bool SyncEngine::Reconfigure(const GlobalConfig& global_config, std::vector<EffectiveRuleConfig> rules, bool once_mode) {
    return Start(global_config, std::move(rules), once_mode);
}

void SyncEngine::HandleIncomingEvent(const FileChangeEvent& event) {
    if (!running_ || !debouncer_) {
        return;
    }
    debouncer_->Push(event);
}

void SyncEngine::DispatchLoop() {
    while (running_) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (!debouncer_) {
            continue;
        }
        auto ready = debouncer_->PopReady();
        for (const auto& event : ready) {
            DispatchEvent(event);
        }
    }
}

void SyncEngine::DispatchEvent(const FileChangeEvent& event) {
    const auto matched_rules = matcher_.Match(event.absolute_path);
    for (const auto& rule : matched_rules) {
        const auto ignore_it = ignore_matchers_.find(rule.rule_id);
        if (ignore_it != ignore_matchers_.end() && ignore_it->second.ShouldIgnore(event.absolute_path)) {
            continue;
        }
        auto task = BuildTask(rule, event);
        auto queue_it = queues_.find(rule.rule_id);
        if (queue_it != queues_.end()) {
            queue_it->second->Enqueue(std::move(task));
        }
    }
}

void SyncEngine::RunStartupFullScan() {
    for (const auto& rule : rules_) {
        if (rule.startup_mode == StartupMode::WatchOnly) {
            continue;
        }
        EnqueueStartupTasksForRule(rule);
    }
}

void SyncEngine::EnqueueStartupTasksForRule(const EffectiveRuleConfig& rule) {
    if (!std::filesystem::exists(rule.local_root)) {
        return;
    }
    auto queue_it = queues_.find(rule.rule_id);
    if (queue_it == queues_.end()) {
        return;
    }
    const auto matcher_it = ignore_matchers_.find(rule.rule_id);
    const IgnoreMatcher* matcher = matcher_it == ignore_matchers_.end() ? nullptr : &matcher_it->second;
    std::error_code ec;

    for (const auto& entry : std::filesystem::recursive_directory_iterator(
             rule.local_root, std::filesystem::directory_options::skip_permission_denied, ec)) {
        if (ec) {
            continue;
        }
        if (matcher != nullptr && matcher->ShouldIgnore(entry.path())) {
            continue;
        }

        FileChangeEvent event;
        event.absolute_path = entry.path();
        event.timestamp = std::chrono::system_clock::now();
        event.type = entry.is_directory(ec) ? EventType::DirCreate : EventType::FileCreate;
        queue_it->second->Enqueue(BuildTask(rule, event));
    }
}

SyncTask SyncEngine::BuildTask(const EffectiveRuleConfig& rule, const FileChangeEvent& event) const {
    SyncTask task;
    task.rule_id = rule.rule_id;
    task.local_root = rule.local_root;
    task.absolute_path = event.absolute_path;
    task.op = EventToOp(event.type);
    task.retry.max_retries = global_config_.retry_max;
    task.retry.base_delay_ms = global_config_.retry_base_ms;

    std::error_code ec;
    const auto relative = std::filesystem::relative(event.absolute_path, rule.local_root, ec);
    task.relative_path = ec ? event.absolute_path.filename().generic_string() : ToGenericPath(relative);
    task.remote_path = JoinRemotePath(rule.remote_root, task.relative_path);
    if (task.op == TaskOperation::RecycleMove) {
        task.recycle_target_path = JoinRemotePath(rule.recycle_dir,
                                                  rule.rule_id + "/" + TimestampUtcForPath() + "/" + task.relative_path);
    }
    return task;
}

bool SyncEngine::ExecuteTask(SyncTask& task) {
    auto client_it = clients_.find(task.rule_id);
    if (client_it == clients_.end()) {
        return false;
    }
    auto logger = GetLogger();
    const auto started = std::chrono::steady_clock::now();
    bool ok = false;

    switch (task.op) {
        case TaskOperation::UploadOverwrite: {
            std::filesystem::path remote_parent = std::filesystem::path(task.remote_path).parent_path();
            if (!remote_parent.empty()) {
                client_it->second->EnsureDirectory(remote_parent.generic_string());
            }
            ok = client_it->second->UploadFile(task.absolute_path, task.remote_path);
            break;
        }
        case TaskOperation::Mkdir:
            ok = client_it->second->EnsureDirectory(task.remote_path);
            break;
        case TaskOperation::RecycleMove: {
            const std::filesystem::path recycle_parent = std::filesystem::path(task.recycle_target_path).parent_path();
            if (!recycle_parent.empty()) {
                client_it->second->EnsureDirectory(recycle_parent.generic_string());
            }
            ok = client_it->second->MoveToRecycle(task.remote_path, task.recycle_target_path);
            break;
        }
    }

    const auto latency_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
    logger->info("rule_id={} op={} local_path={} remote_path={} attempt={} status={} latency_ms={} error={}",
                 task.rule_id, ToString(task.op), task.absolute_path.string(), task.remote_path, task.retry.attempt,
                 ok ? "ok" : "failed", latency_ms, ok ? "-" : "transfer_failed");
    return ok;
}

bool SyncEngine::WaitForDrain(std::chrono::seconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        bool all_empty = true;
        for (const auto& [_, queue] : queues_) {
            if (queue->Size() != 0) {
                all_empty = false;
                break;
            }
        }
        if (all_empty) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return false;
}

}  // namespace keep_sync
