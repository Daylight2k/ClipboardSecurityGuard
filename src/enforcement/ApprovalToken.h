#pragma once

#include "common/Types.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

namespace csg::enforcement {

struct ApprovalContext {
    std::uint32_t clipboardSequence = 0;
    std::string contentFingerprint;
    std::uint32_t destinationPid = 0;
    std::wstring destinationNormalizedPath;
    std::uintptr_t destinationHwnd = 0;
};

class ApprovalToken {
public:
    using Clock = std::chrono::steady_clock;

    ApprovalToken() = default;

    ApprovalToken(
        ApprovalContext context,
        Clock::time_point createdAt,
        std::chrono::milliseconds ttl = kDefaultApprovalTtl)
        : context_(std::move(context)),
          expiresAt_(createdAt + ttl),
          valid_(true),
          consumed_(false) {}

    [[nodiscard]] EnforcementStatus validateAndConsume(
        const ApprovalContext& current,
        Clock::time_point now) noexcept {
        if (!valid_ || consumed_) {
            return EnforcementStatus::InvalidatedExpired;
        }
        if (now > expiresAt_) {
            invalidate();
            return EnforcementStatus::InvalidatedExpired;
        }
        if (current.clipboardSequence != context_.clipboardSequence ||
            current.contentFingerprint != context_.contentFingerprint) {
            invalidate();
            return EnforcementStatus::InvalidatedClipboardChanged;
        }
        if (current.destinationPid != context_.destinationPid ||
            current.destinationNormalizedPath != context_.destinationNormalizedPath ||
            (context_.destinationHwnd != 0 && current.destinationHwnd != context_.destinationHwnd)) {
            invalidate();
            return EnforcementStatus::InvalidatedDestinationChanged;
        }

        consumed_ = true;
        valid_ = false;
        return EnforcementStatus::ApprovedReplayed;
    }

    void invalidate() noexcept {
        valid_ = false;
    }

    [[nodiscard]] bool isActive(Clock::time_point now) const noexcept {
        return valid_ && !consumed_ && now <= expiresAt_;
    }

    [[nodiscard]] bool isConsumed() const noexcept { return consumed_; }
    [[nodiscard]] const ApprovalContext& context() const noexcept { return context_; }

private:
    ApprovalContext context_{};
    Clock::time_point expiresAt_{};
    bool valid_ = false;
    bool consumed_ = false;
};

} // namespace csg::enforcement
