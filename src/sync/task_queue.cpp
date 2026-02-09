#include "sync/task_queue.h"

#include <chrono>

namespace keep_sync {

TaskQueue::TaskQueue(std::string name) : name_(std::move(name)) {}

TaskQueue::~TaskQueue() {
    Stop();
}

void TaskQueue::Start(TaskHandler handler) {
    std::scoped_lock lock(mutex_);
    if (running_) {
        return;
    }
    handler_ = std::move(handler);
    running_ = true;
    worker_ = std::thread([this] { WorkerLoop(); });
}

void TaskQueue::Stop() {
    {
        std::scoped_lock lock(mutex_);
        if (!running_) {
            return;
        }
        running_ = false;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void TaskQueue::Enqueue(SyncTask task) {
    {
        std::scoped_lock lock(mutex_);
        queue_.push(std::move(task));
    }
    cv_.notify_one();
}

size_t TaskQueue::Size() const {
    std::scoped_lock lock(mutex_);
    return queue_.size();
}

void TaskQueue::WorkerLoop() {
    while (true) {
        SyncTask task;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this] { return !running_ || !queue_.empty(); });
            if (!running_ && queue_.empty()) {
                return;
            }
            task = std::move(queue_.front());
            queue_.pop();
        }

        if (!handler_) {
            continue;
        }
        const bool ok = handler_(task);
        if (ok) {
            continue;
        }
        if (task.retry.attempt >= task.retry.max_retries) {
            continue;
        }
        ++task.retry.attempt;
        const auto delay_ms = task.retry.base_delay_ms << (task.retry.attempt - 1);
        std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
        Enqueue(std::move(task));
    }
}

}  // namespace keep_sync

