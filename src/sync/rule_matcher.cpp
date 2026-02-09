#include "sync/rule_matcher.h"

#include <limits>

namespace keep_sync {

RuleMatcher::RuleMatcher(MatchPolicy policy, std::vector<EffectiveRuleConfig> rules)
    : policy_(policy), rules_(std::move(rules)) {}

void RuleMatcher::Update(MatchPolicy policy, std::vector<EffectiveRuleConfig> rules) {
    policy_ = policy;
    rules_ = std::move(rules);
}

std::vector<EffectiveRuleConfig> RuleMatcher::Match(const std::filesystem::path& absolute_path) const {
    std::vector<EffectiveRuleConfig> matched;
    for (const auto& rule : rules_) {
        if (IsPathUnderRoot(absolute_path, rule.local_root)) {
            matched.push_back(rule);
        }
    }
    if (policy_ == MatchPolicy::Fanout || matched.size() <= 1) {
        return matched;
    }
    if (policy_ == MatchPolicy::FirstMatch) {
        return {matched.front()};
    }

    size_t best_length = 0;
    size_t best_index = std::numeric_limits<size_t>::max();
    for (size_t i = 0; i < matched.size(); ++i) {
        const auto length = matched[i].local_root.string().size();
        if (length > best_length) {
            best_length = length;
            best_index = i;
        }
    }
    if (best_index == std::numeric_limits<size_t>::max()) {
        return {};
    }
    return {matched[best_index]};
}

bool RuleMatcher::IsPathUnderRoot(const std::filesystem::path& absolute_path, const std::filesystem::path& root) const {
    const auto normalized_path = absolute_path.lexically_normal();
    const auto normalized_root = root.lexically_normal();
    auto path_it = normalized_path.begin();
    auto root_it = normalized_root.begin();
    for (; root_it != normalized_root.end(); ++root_it, ++path_it) {
        if (path_it == normalized_path.end() || *path_it != *root_it) {
            return false;
        }
    }
    return true;
}

}  // namespace keep_sync

