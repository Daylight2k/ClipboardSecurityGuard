#pragma once

#include "clipboard/ClipboardSnapshot.h"
#include "common/AnalysisWorker.h"

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace csg::analysis {

struct RuleDescriptor {
    std::string ruleId;
    std::string name;
    std::string description;
    FindingSeverity defaultSeverity = FindingSeverity::Warning;
    int defaultScore = 40;
    bool enabledByDefault = true;
};

struct RuleEngineConfig {
    std::unordered_map<std::string, bool> ruleEnabled;
    std::unordered_map<std::string, FindingSeverity> severityOverrides;
    std::vector<std::string> internalDnsSuffixes = {
        ".corp", ".internal", ".intranet", ".local", ".lan"
    };
    std::vector<std::string> internalDomains = {
        "intranet.corp", "git.internal", "wiki.internal"
    };
    std::vector<std::string> confidentialMarkers = {
        "CONFIDENTIAL", "INTERNAL ONLY", "DO NOT DISTRIBUTE", "STRICTLY CONFIDENTIAL"
    };
    std::vector<std::string> criticalKeywords;
    std::vector<std::string> codeRepositoryPaths;

    [[nodiscard]] bool isRuleEnabled(const std::string& ruleId, bool defaultVal = true) const {
        const auto it = ruleEnabled.find(ruleId);
        return (it != ruleEnabled.end()) ? it->second : defaultVal;
    }

    [[nodiscard]] FindingSeverity effectiveSeverity(const std::string& ruleId, FindingSeverity defaultSev) const {
        const auto it = severityOverrides.find(ruleId);
        return (it != severityOverrides.end()) ? it->second : defaultSev;
    }
};

class RuleEngine {
public:
    RuleEngine() = default;
    explicit RuleEngine(RuleEngineConfig config);

    void setConfig(RuleEngineConfig config);
    [[nodiscard]] const RuleEngineConfig& config() const noexcept { return config_; }

    [[nodiscard]] static const std::vector<RuleDescriptor>& defaultCatalog();

    [[nodiscard]] std::vector<Finding> analyze(
        std::string_view normalizedUtf8,
        const CancelToken* cancel = nullptr) const;

private:
    RuleEngineConfig config_;
};

} // namespace csg::analysis
