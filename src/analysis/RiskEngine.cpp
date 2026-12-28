#include "analysis/RiskEngine.h"

#include <algorithm>
#include <sstream>

namespace csg::analysis {

RiskEngine::RiskEngine(RiskThresholds thresholds) : thresholds_(thresholds) {}

void RiskEngine::setThresholds(RiskThresholds thresholds) noexcept {
    thresholds_ = thresholds;
}

RiskEvaluation RiskEngine::evaluate(const std::vector<Finding>& findings) const {
    RiskEvaluation eval{};
    if (findings.empty()) {
        eval.level = RiskLevel::Safe;
        eval.score = 0;
        eval.explanation = "No sensitive patterns detected";
        return eval;
    }

    int maxScore = 0;
    bool hasCritical = false;
    int corroboratingCount = 0;
    const Finding* primary = &findings.front();

    for (const auto& f : findings) {
        if (f.severity == FindingSeverity::Critical) {
            hasCritical = true;
        }
        if (f.score > maxScore) {
            maxScore = f.score;
            primary = &f;
        }
    }

    // Add a small bounded contextual increment (+5 per independent corroborating finding,
    // capped at +15 total, and low-confidence findings alone cannot cross into Critical).
    for (const auto& f : findings) {
        if (&f != primary && f.confidence != FindingConfidence::Low) {
            ++corroboratingCount;
        }
    }

    const int bonus = std::min(corroboratingCount * 5, 15);
    int totalScore = std::min(maxScore + bonus, constants::kMaxRiskScore);

    // Prevent multiple Warning-only findings from escalating to Critical unless
    // a Critical finding is present (Master Spec Section 5.3).
    if (!hasCritical && totalScore > thresholds_.warningMaxScore) {
        totalScore = thresholds_.warningMaxScore;
    }

    eval.score = totalScore;

    if (hasCritical || totalScore > thresholds_.warningMaxScore) {
        eval.level = RiskLevel::Critical;
    } else if (totalScore > thresholds_.safeMaxScore) {
        eval.level = RiskLevel::Warning;
    } else {
        eval.level = RiskLevel::Safe;
    }

    std::ostringstream oss;
    oss << primary->displayMessage;
    if (findings.size() > 1) {
        oss << " (+" << (findings.size() - 1) << " additional finding"
            << (findings.size() > 2 ? "s" : "") << ")";
    }
    eval.explanation = oss.str();
    return eval;
}

} // namespace csg::analysis
