#include "transfer/curl_transfer_client.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

#include <curl/curl.h>

#include "log/logger.h"

namespace keep_sync {

namespace {

class CurlGlobalState {
public:
    CurlGlobalState() { curl_global_init(CURL_GLOBAL_DEFAULT); }
    ~CurlGlobalState() { curl_global_cleanup(); }
};

CurlGlobalState g_curl_state;

std::string BuildMkdirCommand(Protocol protocol, const std::string& directory) {
    if (protocol == Protocol::Sftp) {
        return "mkdir " + directory;
    }
    return "MKD " + directory;
}

std::pair<std::string, std::string> BuildRenameCommands(Protocol protocol, const std::string& from,
                                                         const std::string& to) {
    if (protocol == Protocol::Sftp) {
        return {"rename " + from + " " + to, ""};
    }
    return {"RNFR " + from, "RNTO " + to};
}

}  // namespace

CurlTransferClient::CurlTransferClient(EffectiveRuleConfig rule) : rule_(std::move(rule)) {}

CurlTransferClient::~CurlTransferClient() = default;

bool CurlTransferClient::UploadFile(const std::filesystem::path& local_path, const std::string& remote_path) {
    FILE* file = std::fopen(local_path.string().c_str(), "rb");
    if (file == nullptr) {
        auto logger = GetLogger();
        logger->error("rule_id={} op=upload status=error local_path={} error=open_failed", rule_.rule_id,
                      local_path.string());
        return false;
    }

    std::unique_ptr<FILE, decltype(&std::fclose)> file_guard(file, std::fclose);
    auto* curl = curl_easy_init();
    if (curl == nullptr) {
        return false;
    }
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl_guard(curl, curl_easy_cleanup);

    if (!InitializeHandle(curl, remote_path)) {
        return false;
    }

    std::error_code ec;
    const auto file_size = std::filesystem::file_size(local_path, ec);
    curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
    curl_easy_setopt(curl, CURLOPT_READDATA, file_guard.get());
    if (!ec) {
        curl_easy_setopt(curl, CURLOPT_INFILESIZE_LARGE, static_cast<curl_off_t>(file_size));
    }
    const auto code = curl_easy_perform(curl);
    const bool ok = code == CURLE_OK;
    auto logger = GetLogger();
    if (!ok) {
        logger->error("rule_id={} op=upload status=error local_path={} remote_path={} error={}", rule_.rule_id,
                      local_path.string(), remote_path, curl_easy_strerror(code));
    }
    return ok;
}

bool CurlTransferClient::EnsureDirectory(const std::string& remote_dir) {
    const auto normalized = NormalizeRemotePath(remote_dir);
    if (normalized == "/") {
        return true;
    }

    std::string current;
    std::stringstream stream(normalized);
    std::string segment;
    while (std::getline(stream, segment, '/')) {
        if (segment.empty()) {
            continue;
        }
        current += "/" + segment;
        auto* curl = curl_easy_init();
        if (curl == nullptr) {
            return false;
        }
        std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl_guard(curl, curl_easy_cleanup);
        if (!InitializeHandle(curl, current)) {
            return false;
        }

        struct curl_slist* commands = nullptr;
        commands = curl_slist_append(commands, BuildMkdirCommand(rule_.protocol, current).c_str());
        std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> cmd_guard(commands, curl_slist_free_all);
        curl_easy_setopt(curl, CURLOPT_QUOTE, cmd_guard.get());
        const auto code = curl_easy_perform(curl);
        if (code != CURLE_OK) {
            auto logger = GetLogger();
            logger->debug("rule_id={} op=mkdir status=best_effort remote_path={} error={}", rule_.rule_id, current,
                          curl_easy_strerror(code));
        }
    }
    return true;
}

bool CurlTransferClient::MoveToRecycle(const std::string& remote_path, const std::string& recycle_path) {
    auto* curl = curl_easy_init();
    if (curl == nullptr) {
        return false;
    }
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl_guard(curl, curl_easy_cleanup);
    if (!InitializeHandle(curl, remote_path)) {
        return false;
    }

    const auto commands = BuildRenameCommands(rule_.protocol, remote_path, recycle_path);
    struct curl_slist* raw_commands = nullptr;
    raw_commands = curl_slist_append(raw_commands, commands.first.c_str());
    if (!commands.second.empty()) {
        raw_commands = curl_slist_append(raw_commands, commands.second.c_str());
    }
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> cmd_guard(raw_commands, curl_slist_free_all);
    curl_easy_setopt(curl, CURLOPT_QUOTE, cmd_guard.get());
    const auto code = curl_easy_perform(curl);
    const bool ok = code == CURLE_OK;
    if (!ok) {
        auto logger = GetLogger();
        logger->error("rule_id={} op=recycle_move status=error remote_path={} recycle_path={} error={}", rule_.rule_id,
                      remote_path, recycle_path, curl_easy_strerror(code));
    }
    return ok;
}

bool CurlTransferClient::PathExists(const std::string& remote_path) {
    auto* curl = curl_easy_init();
    if (curl == nullptr) {
        return false;
    }
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl_guard(curl, curl_easy_cleanup);
    if (!InitializeHandle(curl, remote_path)) {
        return false;
    }
    curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    const auto code = curl_easy_perform(curl);
    return code == CURLE_OK;
}

bool CurlTransferClient::InitializeHandle(void* curl_handle, const std::string& remote_path) {
    auto* curl = static_cast<CURL*>(curl_handle);
    const auto url = BuildUrl(remote_path);
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERNAME, rule_.username.c_str());
    curl_easy_setopt(curl, CURLOPT_PASSWORD, rule_.password.c_str());
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, rule_.timeout_sec);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, rule_.timeout_sec);
    curl_easy_setopt(curl, CURLOPT_FTP_CREATE_MISSING_DIRS, CURLFTP_CREATE_DIR_RETRY);
    if (rule_.protocol == Protocol::Ftp) {
        curl_easy_setopt(curl, CURLOPT_FTP_USE_EPSV, 1L);
        curl_easy_setopt(curl, CURLOPT_FTPPORT, rule_.passive_mode ? nullptr : "-");
    }
    return true;
}

std::string CurlTransferClient::BuildUrl(const std::string& remote_path) const {
    const auto normalized = NormalizeRemotePath(remote_path);
    return ProtocolPrefix() + "://" + rule_.host + ":" + std::to_string(rule_.port) + normalized;
}

std::string CurlTransferClient::ProtocolPrefix() const {
    return rule_.protocol == Protocol::Sftp ? "sftp" : "ftp";
}

std::unique_ptr<TransferClient> CreateTransferClient(const EffectiveRuleConfig& rule) {
    return std::make_unique<CurlTransferClient>(rule);
}

std::string NormalizeRemotePath(const std::string& path) {
    if (path.empty()) {
        return "/";
    }
    std::string normalized = path;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    if (normalized.front() != '/') {
        normalized.insert(normalized.begin(), '/');
    }
    while (normalized.size() > 1 && normalized.back() == '/') {
        normalized.pop_back();
    }
    return normalized;
}

std::string JoinRemotePath(const std::string& base, const std::string& relative) {
    const auto normalized_base = NormalizeRemotePath(base);
    std::string normalized_relative = relative;
    std::replace(normalized_relative.begin(), normalized_relative.end(), '\\', '/');
    while (!normalized_relative.empty() && normalized_relative.front() == '/') {
        normalized_relative.erase(normalized_relative.begin());
    }
    if (normalized_relative.empty()) {
        return normalized_base;
    }
    if (normalized_base == "/") {
        return "/" + normalized_relative;
    }
    return normalized_base + "/" + normalized_relative;
}

}  // namespace keep_sync
