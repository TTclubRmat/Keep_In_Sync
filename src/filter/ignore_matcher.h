#pragma once

#include <filesystem>
#include <string>
#include <unordered_set>
#include <vector>

namespace keep_sync {

class IgnoreMatcher {
public:
    IgnoreMatcher() = default;
    IgnoreMatcher(std::vector<std::string> ignore_dirs, std::vector<std::string> ignore_files);

    bool ShouldIgnore(const std::filesystem::path& absolute_path) const;

private:
    std::unordered_set<std::string> ignore_dirs_;
    std::unordered_set<std::string> ignore_files_;
};

}  // namespace keep_sync

