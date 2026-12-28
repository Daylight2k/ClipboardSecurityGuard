#pragma once

#include "analysis/RuleEngine.h"
#include "clipboard/ClipboardSnapshot.h"
#include "common/Constants.h"
#include "common/Types.h"
#include "policy/TrustedAppStore.h"

#include <cstddef>
#include <string>

namespace csg::policy {

enum class ProtectionMode {
    PasteGuard = 0, // Allow copy, intercept Ctrl+V / Shift+Insert into external apps
    CopyGuard = 1   // Intercept sensitive text immediately on copy (quarantine until confirmed)
};

enum class PolicyAction {
    Allow = 0,
    Confirm = 1
};

enum class PolicyDecision {
    Allow = 0,
    Confirm = 1,
    ConfirmProminent = 2,
    WarnMonitorOnly = 3
};

struct AppSettings {
    // General
    bool startWithWindows = false;
    bool startMonitoring = true;
    bool showTrayNotifications = true;
    std::string language = "en"; // "en", "vi", "ko"

    // Policy
    ProtectionMode protectionMode = ProtectionMode::PasteGuard;
    bool unknownDestinationIsExternal = true;
    PolicyAction warningAction = PolicyAction::Confirm;
    PolicyAction criticalAction = PolicyAction::Confirm;
    int approvalTtlMs = static_cast<int>(constants::kDefaultApprovalTtl.count());

    // Analysis
    std::size_t maxTextBytes = constants::kDefaultMaxTextBytes;
    int safeMaxScore = constants::kDefaultSafeMaxScore;
    int warningMaxScore = constants::kDefaultWarningMaxScore;

    // History
    bool historyEnabled = true;
    int retentionDays = constants::kDefaultRetentionDays;
    bool storeRawClipboard = false; // Always false in MVP.

    // Rules
    analysis::RuleEngineConfig ruleConfig;

    // Clamps/normalizes invalid values to safe documented defaults.
    void validate();
};

struct PastePolicyResult {
    PolicyDecision decision = PolicyDecision::Allow;
    bool destinationIsTrusted = false;
    bool destinationIsUnknown = false;
    std::string reason;
};

class PolicyEngine {
public:
    PolicyEngine() = default;

    void setSettings(AppSettings settings);
    [[nodiscard]] const AppSettings& settings() const noexcept { return settings_; }

    [[nodiscard]] PastePolicyResult evaluatePaste(
        const ClipboardSnapshot& snapshot,
        const ProcessIdentity& destination,
        const TrustedAppStore& trustedApps,
        bool hookEnforcementAvailable = true) const;

private:
    AppSettings settings_;
};

} // namespace csg::policy
