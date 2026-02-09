#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "config/config_types.h"
#include "transfer/transfer_client.h"

namespace keep_sync {

class CurlTransferClient final : public TransferClient {
public:
    explicit CurlTransferClient(EffectiveRuleConfig rule);
    ~CurlTransferClient() override;

    bool UploadFile(const std::filesystem::path& local_path, const std::string& remote_path) override;
    bool EnsureDirectory(const std::string& remote_dir) override;
    bool MoveToRecycle(const std::string& remote_path, const std::string& recycle_path) override;
    bool PathExists(const std::string& remote_path) override;

private:
    bool InitializeHandle(void* curl_handle, const std::string& remote_path);
    std::string BuildUrl(const std::string& remote_path) const;
    std::string ProtocolPrefix() const;

    EffectiveRuleConfig rule_;
};

}  // namespace keep_sync
