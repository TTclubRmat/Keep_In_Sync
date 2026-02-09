#include "filter/ignore_matcher.h"

#include <algorithm>
#include <cctype>

namespace keep_sync {

namespace {

std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

}  // namespace

IgnoreMatcher::IgnoreMatcher(std::vector<std::string> ignore_dirs, std::vector<std::string> ignore_files) {
    for (auto& dir : ignore_dirs) {
        ignore_dirs_.insert(Lower(std::move(dir)));
    }
    for (auto& file : ignore_files) {
        ignore_files_.insert(Lower(std::move(file)));
    }
}

bool IgnoreMatcher::ShouldIgnore(const std::filesystem::path& absolute_path) const {
    if (absolute_path.empty()) {
        return false;
    }
    const auto file_name = Lower(absolute_path.filename().string());
    if (ignore_files_.contains(file_name) || ignore_dirs_.contains(file_name)) {
        return true;
    }
    for (const auto& part : absolute_path) {
        const auto part_name = Lower(part.string());
        if (ignore_dirs_.contains(part_name)) {
            return true;
        }
    }
    return false;
}

}  // namespace keep_sync
