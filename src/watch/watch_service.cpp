#include "watch/watch_service.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <utility>

#include <efsw/efsw.hpp>

#include "log/logger.h"

namespace keep_sync {

class WatchService::Listener : public efsw::FileWatchListener {
public:
    Listener(std::unordered_map<efsw::WatchID, std::filesystem::path>* roots, EventCallback callback, std::mutex* mutex)
        : roots_(roots), callback_(std::move(callback)), mutex_(mutex) {}

    void handleFileAction(efsw::WatchID watch_id, const std::string& dir, const std::string& filename,
                          efsw::Action action, std::string old_filename) override {
        std::filesystem::path root;
        {
            std::scoped_lock lock(*mutex_);
            auto it = roots_->find(watch_id);
            if (it == roots_->end()) {
                return;
            }
            root = it->second;
        }

        const std::filesystem::path dir_path(dir);
        const auto absolute_path =
            (dir_path.is_absolute() ? (dir_path / filename) : (root / dir_path / filename)).lexically_normal();
        FileChangeEvent event;
        event.absolute_path = absolute_path;
        event.timestamp = std::chrono::system_clock::now();

        switch (action) {
            case efsw::Actions::Add:
                event.type = std::filesystem::is_directory(absolute_path) ? EventType::DirCreate : EventType::FileCreate;
                callback_(event);
                break;
            case efsw::Actions::Modified:
                event.type = EventType::FileModify;
                callback_(event);
                break;
            case efsw::Actions::Delete:
                event.type = EventType::FileDelete;
                callback_(event);
                break;
            case efsw::Actions::Moved: {
                FileChangeEvent delete_event = event;
                delete_event.absolute_path =
                    (dir_path.is_absolute() ? (dir_path / old_filename) : (root / dir_path / old_filename))
                        .lexically_normal();
                delete_event.type = EventType::FileDelete;
                callback_(delete_event);

                event.type = std::filesystem::is_directory(absolute_path) ? EventType::DirCreate : EventType::FileCreate;
                callback_(event);
                break;
            }
            default:
                break;
        }
    }

private:
    std::unordered_map<efsw::WatchID, std::filesystem::path>* roots_;
    EventCallback callback_;
    std::mutex* mutex_;
};

WatchService::WatchService() = default;

WatchService::~WatchService() {
    Stop();
}

bool WatchService::Start(const std::vector<EffectiveRuleConfig>& rules, EventCallback callback) {
    Stop();
    if (rules.empty()) {
        return false;
    }

    watcher_ = std::make_unique<efsw::FileWatcher>();
    listener_ = std::make_unique<Listener>(&watch_roots_, std::move(callback), &mutex_);

    {
        std::scoped_lock lock(mutex_);
        watch_roots_.clear();
        for (const auto& rule : rules) {
            if (!std::filesystem::exists(rule.local_root)) {
                continue;
            }
            const auto watch_id = watcher_->addWatch(rule.local_root.string(), listener_.get(), true);
            watch_roots_[watch_id] = rule.local_root;
        }
    }
    running_ = true;
    watcher_->watch();
    auto logger = GetLogger();
    logger->info("watch_service status=started watch_count={}", watch_roots_.size());
    return true;
}

void WatchService::Stop() {
    if (!running_) {
        return;
    }
    running_ = false;
    {
        std::scoped_lock lock(mutex_);
        if (watcher_) {
            for (const auto& [watch_id, _] : watch_roots_) {
                watcher_->removeWatch(watch_id);
            }
        }
        watch_roots_.clear();
    }
    listener_.reset();
    watcher_.reset();
}

}  // namespace keep_sync
