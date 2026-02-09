#include "watch/reconciler.h"

#include <chrono>
#include <system_error>

#include "filter/ignore_matcher.h"

namespace keep_sync {

Reconciler::~Reconciler() {
    Stop();
}

void Reconciler::Start(std::vector<EffectiveRuleConfig> rules, std::chrono::seconds interval, EventCallback callback) {
    Stop();
    rules_ = std::move(rules);
    interval_ = interval;
    callback_ = std::move(callback);
    last_snapshots_.clear();
    for (const auto& rule : rules_) {
        last_snapshots_[rule.rule_id] = BuildSnapshot(rule);
    }
    running_ = true;
    worker_ = std::thread([this] { RunLoop(); });
}

void Reconciler::Stop() {
    running_ = false;
    if (worker_.joinable()) {
        worker_.join();
    }
}

Reconciler::Snapshot Reconciler::BuildSnapshot(const EffectiveRuleConfig& rule) const {
    Snapshot snapshot;
    if (!std::filesystem::exists(rule.local_root)) {
        return snapshot;
    }

    IgnoreMatcher matcher(rule.ignore_dirs, rule.ignore_files);
    std::error_code ec;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(
             rule.local_root, std::filesystem::directory_options::skip_permission_denied, ec)) {
        if (ec) {
            continue;
        }
        if (matcher.ShouldIgnore(entry.path())) {
            continue;
        }
        const auto relative = std::filesystem::relative(entry.path(), rule.local_root, ec).lexically_normal().string();
        if (ec || relative.empty() || relative == ".") {
            continue;
        }
        EntryMeta meta;
        meta.is_dir = entry.is_directory(ec);
        meta.mtime = entry.last_write_time(ec);
        meta.size = meta.is_dir ? 0 : entry.file_size(ec);
        snapshot[relative] = meta;
    }
    return snapshot;
}

void Reconciler::RunLoop() {
    while (running_) {
        std::this_thread::sleep_for(interval_);
        if (!running_) {
            break;
        }

        for (const auto& rule : rules_) {
            const auto current = BuildSnapshot(rule);
            auto& previous = last_snapshots_[rule.rule_id];

            for (const auto& [relative, meta] : current) {
                const auto it = previous.find(relative);
                FileChangeEvent event;
                event.absolute_path = (rule.local_root / relative).lexically_normal();
                event.timestamp = std::chrono::system_clock::now();
                if (it == previous.end()) {
                    event.type = meta.is_dir ? EventType::DirCreate : EventType::FileCreate;
                    callback_(event);
                } else if (IsModified(meta, it->second)) {
                    event.type = meta.is_dir ? EventType::DirCreate : EventType::FileModify;
                    callback_(event);
                }
            }

            for (const auto& [relative, meta] : previous) {
                if (current.contains(relative)) {
                    continue;
                }
                FileChangeEvent event;
                event.absolute_path = (rule.local_root / relative).lexically_normal();
                event.timestamp = std::chrono::system_clock::now();
                event.type = meta.is_dir ? EventType::DirDelete : EventType::FileDelete;
                callback_(event);
            }
            previous = current;
        }
    }
}

bool Reconciler::IsModified(const EntryMeta& lhs, const EntryMeta& rhs) {
    if (lhs.is_dir != rhs.is_dir) {
        return true;
    }
    if (lhs.is_dir) {
        return lhs.mtime != rhs.mtime;
    }
    return lhs.mtime != rhs.mtime || lhs.size != rhs.size;
}

}  // namespace keep_sync

