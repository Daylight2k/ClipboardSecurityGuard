#include "policy/PolicyEngine.h"

#include <algorithm>

namespace csg::policy {

void AppSettings::validate() {
    if (language != "en" && language != "vi" && language != "ko") {
        language = "en";
    }
    if (approvalTtlMs < 1000 || approvalTtlMs > 120000) {
        approvalTtlMs = static_cast<int>(constants::kDefaultApprovalTtl.count());
    }
    if (maxTextBytes < 4096 || maxTextBytes > 16 * 1024 * 1024) {
        maxTextBytes = constants::kDefaultMaxTextBytes;
    }
    if (safeMaxScore < 0 || safeMaxScore >= 90) {
        safeMaxScore = constants::kDefaultSafeMaxScore;
    }
    if (warningMaxScore <= safeMaxScore || warningMaxScore >= 100) {
        warningMaxScore = std::max(safeMaxScore + 10, constants::kDefaultWarningMaxScore);
    }
    if (retentionDays != 0 && retentionDays != 7 && retentionDays != 30 && retentionDays != 90) {
        retentionDays = constants::kDefaultRetentionDays;
    }
    // Non-negotiable MVP rule: never store raw clipboard content.
    storeRawClipboard = false;
}

void PolicyEngine::setSettings(AppSettings settings) {
    settings.validate();
    settings_ = std::move(settings);
}

PastePolicyResult PolicyEngine::evaluatePaste(
    const ClipboardSnapshot& snapshot,
    const ProcessIdentity& destination,
    const TrustedAppStore& trustedApps,
    bool hookEnforcementAvailable) const {
    PastePolicyResult res{};
    res.destinationIsUnknown = destination.isUnknown();
    res.destinationIsTrusted = !res.destinationIsUnknown && trustedApps.isTrusted(destination);

    // Safe content is always allowed with zero friction.
    if (snapshot.riskLevel == RiskLevel::Safe) {
        res.decision = PolicyDecision::Allow;
        res.reason = "Clipboard content classified as Safe";
        return res;
    }

    // Unsupported or failed analysis: never classified as Safe, but do not block normal use
    // silently; allow and surface status transparently.
    if (snapshot.riskLevel == RiskLevel::Unknown || snapshot.riskLevel == RiskLevel::Unsupported) {
        res.decision = PolicyDecision::Allow;
        res.reason = "Clipboard content is Unsupported or Unknown (not classified as Safe)";
        return res;
    }

    // Trusted destination: allow under user-configured trust policy.
    if (res.destinationIsTrusted) {
        res.decision = PolicyDecision::Allow;
        res.reason = "Destination application is explicitly trusted";
        return res;
    }

    // Unknown destination policy (default: treat unknown as external).
    if (res.destinationIsUnknown && !settings_.unknownDestinationIsExternal) {
        res.decision = PolicyDecision::Allow;
        res.reason = "Unknown destination allowed by policy";
        return res;
    }

    // External (or unknown-as-external) destination with Warning or Critical content.
    const bool isCritical = (snapshot.riskLevel == RiskLevel::Critical);
    const PolicyAction configuredAction = isCritical ? settings_.criticalAction : settings_.warningAction;

    if (configuredAction == PolicyAction::Allow) {
        res.decision = PolicyDecision::Allow;
        res.reason = "Configured policy allows this risk level";
        return res;
    }

    if (!hookEnforcementAvailable) {
        res.decision = PolicyDecision::WarnMonitorOnly;
        res.reason = "Enforcement hook unavailable; monitor-only warning";
        return res;
    }

    res.decision = isCritical ? PolicyDecision::ConfirmProminent : PolicyDecision::Confirm;
    res.reason = isCritical
        ? "Critical clipboard content targeting external destination"
        : "Warning clipboard content targeting external destination";
    return res;
}

} // namespace csg::policy
