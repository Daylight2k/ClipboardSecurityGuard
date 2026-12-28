#pragma once

#include "clipboard/ClipboardSnapshot.h"
#include "common/Constants.h"

#include <string>
#include <vector>

namespace csg::analysis {

struct RiskThresholds {
    int safeMaxScore = constants::kDefaultSafeMaxScore;       // 0..29 => Safe
    int warningMaxScore = constants::kDefaultWarningMaxScore; // 30..69 => Warning, 70..100 => Critical
};

struct RiskEvaluation {
    RiskLevel level = RiskLevel::Safe;
    int score = 0;
    std::string explanation;
};

class RiskEngine {
public:
    explicit RiskEngine(RiskThresholds thresholds = {});

    void setThresholds(RiskThresholds thresholds) noexcept;
    [[nodiscard]] const RiskThresholds& thresholds() const noexcept { return thresholds_; }

    [[nodiscard]] RiskEvaluation evaluate(const std::vector<Finding>& findings) const;

private:
    RiskThresholds thresholds_;
};

} // namespace csg::analysis
