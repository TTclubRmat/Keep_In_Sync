#include "filter/debouncer.h"

namespace keep_sync {

namespace {

bool IsDelete(EventType type) {
    return type == EventType::FileDelete || type == EventType::DirDelete;
}

bool IsCreate(EventType type) {
    return type == EventType::FileCreate || type == EventType::DirCreate;
}

bool IsDirectory(EventType type) {
    return type == EventType::DirCreate || type == EventType::DirDelete;
}

}  // namespace

Debouncer::Debouncer(std::chrono::milliseconds debounce_window) : debounce_window_(debounce_window) {}

void Debouncer::Push(const FileChangeEvent& event) {
    std::scoped_lock lock(mutex_);
    const auto key = event.absolute_path.lexically_normal().string();
    auto it = pending_.find(key);
    if (it == pending_.end()) {
        pending_[key] = PendingEvent{event, std::chrono::steady_clock::now()};
        return;
    }
    it->second.event.type = MergeEventType(it->second.event.type, event.type);
    it->second.event.timestamp = event.timestamp;
    it->second.last_update = std::chrono::steady_clock::now();
}

std::vector<FileChangeEvent> Debouncer::PopReady() {
    std::vector<FileChangeEvent> ready;
    const auto now = std::chrono::steady_clock::now();

    std::scoped_lock lock(mutex_);
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (now - it->second.last_update >= debounce_window_) {
            ready.push_back(it->second.event);
            it = pending_.erase(it);
        } else {
            ++it;
        }
    }
    return ready;
}

std::vector<FileChangeEvent> Debouncer::DrainAll() {
    std::vector<FileChangeEvent> events;
    std::scoped_lock lock(mutex_);
    events.reserve(pending_.size());
    for (const auto& [_, pending] : pending_) {
        events.push_back(pending.event);
    }
    pending_.clear();
    return events;
}

EventType Debouncer::MergeEventType(EventType current, EventType incoming) {
    if (IsDelete(current) || IsDelete(incoming)) {
        return IsDirectory(current) || IsDirectory(incoming) ? EventType::DirDelete : EventType::FileDelete;
    }
    if (IsCreate(current) || IsCreate(incoming)) {
        return IsDirectory(current) || IsDirectory(incoming) ? EventType::DirCreate : EventType::FileCreate;
    }
    return IsDirectory(current) || IsDirectory(incoming) ? EventType::DirCreate : EventType::FileModify;
}

}  // namespace keep_sync

