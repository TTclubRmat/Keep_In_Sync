#include "config/config_types.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace keep_sync {

namespace {

std::string Trim(std::string value) {
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), not_space));
    value.erase(std::find_if(value.rbegin(), value.rend(), not_space).base(), value.end());
    return value;
}

}  // namespace

std::string ToString(Protocol value) {
    switch (value) {
        case Protocol::Ftp:
            return "ftp";
        case Protocol::Sftp:
            return "sftp";
    }
    return "unknown";
}

std::string ToString(MatchPolicy value) {
    switch (value) {
        case MatchPolicy::Fanout:
            return "fanout";
        case MatchPolicy::FirstMatch:
            return "first_match";
        case MatchPolicy::LongestPrefix:
            return "longest_prefix";
    }
    return "unknown";
}

std::string ToString(StartupMode value) {
    switch (value) {
        case StartupMode::Inherit:
            return "inherit";
        case StartupMode::FullScan:
            return "full_scan";
        case StartupMode::WatchOnly:
            return "watch_only";
    }
    return "unknown";
}

std::string ToString(EventType value) {
    switch (value) {
        case EventType::FileCreate:
            return "file_create";
        case EventType::FileModify:
            return "file_modify";
        case EventType::FileDelete:
            return "file_delete";
        case EventType::DirCreate:
            return "dir_create";
        case EventType::DirDelete:
            return "dir_delete";
    }
    return "unknown";
}

std::string ToString(TaskOperation value) {
    switch (value) {
        case TaskOperation::UploadOverwrite:
            return "upload_overwrite";
        case TaskOperation::Mkdir:
            return "mkdir_p";
        case TaskOperation::RecycleMove:
            return "recycle_move";
    }
    return "unknown";
}

bool ParseBool(const std::string& value, bool default_value) {
    std::string lower = value;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    lower = Trim(lower);
    if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") {
        return true;
    }
    if (lower == "false" || lower == "0" || lower == "no" || lower == "off") {
        return false;
    }
    return default_value;
}

std::vector<std::string> SplitCsv(const std::string& value) {
    std::vector<std::string> output;
    std::stringstream stream(value);
    std::string token;
    while (std::getline(stream, token, ',')) {
        token = Trim(token);
        if (!token.empty()) {
            output.push_back(token);
        }
    }
    return output;
}

}  // namespace keep_sync

