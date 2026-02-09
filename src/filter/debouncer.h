#pragma once

#include <chrono>
#include <filesystem>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "config/config_types.h"

namespace keep_sync {

class Debouncer {
public:
    explicit Debouncer(std::chrono::milliseconds debounce_window);

    void Push(const FileChangeEvent& event);
    std::vector<FileChangeEvent> PopReady();
    std::vector<FileChangeEvent> DrainAll();

private:
    struct PendingEvent {
        FileChangeEvent event;
        std::chrono::steady_clock::time_point last_update;
    };

    static EventType MergeEventType(EventType current, EventType incoming);

    std::chrono::milliseconds debounce_window_;
    std::unordered_map<std::string, PendingEvent> pending_;
    std::mutex mutex_;
};

}  // namespace keep_sync

