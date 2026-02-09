#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

#include "config/config_types.h"

namespace keep_sync {

class TaskQueue {
public:
    using TaskHandler = std::function<bool(SyncTask&)>;

    explicit TaskQueue(std::string name);
    ~TaskQueue();

    TaskQueue(const TaskQueue&) = delete;
    TaskQueue& operator=(const TaskQueue&) = delete;

    void Start(TaskHandler handler);
    void Stop();
    void Enqueue(SyncTask task);
    size_t Size() const;

private:
    void WorkerLoop();

    std::string name_;
    TaskHandler handler_;
    std::atomic<bool> running_{false};
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<SyncTask> queue_;
    std::thread worker_;
};

}  // namespace keep_sync

