#pragma once

#include <filesystem>
#include <vector>

#include "config/config_types.h"

namespace keep_sync {

class RuleMatcher {
public:
    RuleMatcher() = default;
    RuleMatcher(MatchPolicy policy, std::vector<EffectiveRuleConfig> rules);

    void Update(MatchPolicy policy, std::vector<EffectiveRuleConfig> rules);
    std::vector<EffectiveRuleConfig> Match(const std::filesystem::path& absolute_path) const;

private:
    bool IsPathUnderRoot(const std::filesystem::path& absolute_path, const std::filesystem::path& root) const;

    MatchPolicy policy_ = MatchPolicy::Fanout;
    std::vector<EffectiveRuleConfig> rules_;
};

}  // namespace keep_sync

