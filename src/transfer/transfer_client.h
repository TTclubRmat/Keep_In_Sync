#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "config/config_types.h"

namespace keep_sync {

class TransferClient {
public:
    virtual ~TransferClient() = default;

    virtual bool UploadFile(const std::filesystem::path& local_path, const std::string& remote_path) = 0;
    virtual bool EnsureDirectory(const std::string& remote_dir) = 0;
    virtual bool MoveToRecycle(const std::string& remote_path, const std::string& recycle_path) = 0;
    virtual bool PathExists(const std::string& remote_path) = 0;
};

std::unique_ptr<TransferClient> CreateTransferClient(const EffectiveRuleConfig& rule);
std::string NormalizeRemotePath(const std::string& path);
std::string JoinRemotePath(const std::string& base, const std::string& relative);

}  // namespace keep_sync

