#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace csg {

enum class RiskLevel : std::uint8_t {
    Unknown = 0,
    Safe = 1,
    Warning = 2,
    Critical = 3,
    Unsupported = 4
};

enum class EnforcementStatus : std::uint8_t {
    Allowed = 0,
    SuppressedPendingConfirm = 1,
    ApprovedReplayed = 2,
    CancelledByUser = 3,
    InvalidatedClipboardChanged = 4,
    InvalidatedDestinationChanged = 5,
    InvalidatedExpired = 6,
    MonitorOnlyHookUnavailable = 7,
    ReplayFailedUipiOrFocus = 8
};

enum class PasteShortcut : std::uint8_t {
    CtrlV = 0,
    ShiftInsert = 1
};

struct ClipboardFormatFlags {
    bool hasUnicodeText = false;
    bool hasAnsiText = false;
    bool hasHtml = false;
    bool hasRtf = false;
    bool hasFileDrop = false;
    bool hasImage = false;
    bool hasOtherFormats = false;
};

enum class ClipboardReadStatus : std::uint8_t {
    Ok = 0,
    Empty = 1,
    OpenFailed = 2,
    TooLarge = 3,
    UnsupportedFormatOnly = 4,
    DecodeFailed = 5
};

struct ProcessIdentity {
    std::uint32_t processId = 0;
    std::uintptr_t windowHandle = 0;
    std::wstring executablePath;
    std::wstring normalizedPath;
    std::wstring executableName;
    bool resolved = false;
    bool accessDenied = false;
    std::uint32_t win32Error = 0;

    [[nodiscard]] bool isUnknown() const noexcept {
        return !resolved || normalizedPath.empty();
    }
};

struct SavedClipboardFormat {
    std::uint32_t format = 0;
    std::vector<std::uint8_t> bytes;
};

struct ClipboardCapture {
    std::uint32_t sequenceNumber = 0;
    std::chrono::system_clock::time_point capturedAtUtc{};
    ClipboardReadStatus status = ClipboardReadStatus::Empty;
    ClipboardFormatFlags formats{};
    std::size_t textByteSize = 0;
    std::string utf8Text;      // Held transiently in memory only; never persisted or logged.
    std::string htmlFormatRaw; // Optional CF_HTML payload (Excel/Word/Web rich formatting); transient only.
    std::optional<ProcessIdentity> sourceProcess;
};

constexpr std::size_t kDefaultMaxClipboardBytes = 4 * 1024 * 1024;   // 4 MiB CF_UNICODETEXT scan limit
constexpr std::size_t kDefaultMaxHtmlBytes = 32 * 1024 * 1024;       // 32 MiB CF_HTML masking limit (Excel styled tables are verbose)
constexpr std::size_t kDefaultMaxQuarantineBytes = 64 * 1024 * 1024; // 64 MiB total RAM quarantine cap
constexpr std::chrono::milliseconds kDefaultApprovalTtl{30000};

[[nodiscard]] inline const char* toString(PasteShortcut shortcut) noexcept {
    switch (shortcut) {
        case PasteShortcut::CtrlV:
            return "Ctrl+V";
        case PasteShortcut::ShiftInsert:
            return "Shift+Insert";
    }
    return "Unknown";
}

[[nodiscard]] inline const char* toString(ClipboardReadStatus status) noexcept {
    switch (status) {
        case ClipboardReadStatus::Ok:
            return "Ok";
        case ClipboardReadStatus::Empty:
            return "Empty";
        case ClipboardReadStatus::OpenFailed:
            return "OpenFailed";
        case ClipboardReadStatus::TooLarge:
            return "TooLarge";
        case ClipboardReadStatus::UnsupportedFormatOnly:
            return "UnsupportedFormatOnly";
        case ClipboardReadStatus::DecodeFailed:
            return "DecodeFailed";
    }
    return "Unknown";
}

[[nodiscard]] inline const char* toString(EnforcementStatus status) noexcept {
    switch (status) {
        case EnforcementStatus::Allowed:
            return "Allowed";
        case EnforcementStatus::SuppressedPendingConfirm:
            return "SuppressedPendingConfirm";
        case EnforcementStatus::ApprovedReplayed:
            return "ApprovedReplayed";
        case EnforcementStatus::CancelledByUser:
            return "CancelledByUser";
        case EnforcementStatus::InvalidatedClipboardChanged:
            return "InvalidatedClipboardChanged";
        case EnforcementStatus::InvalidatedDestinationChanged:
            return "InvalidatedDestinationChanged";
        case EnforcementStatus::InvalidatedExpired:
            return "InvalidatedExpired";
        case EnforcementStatus::MonitorOnlyHookUnavailable:
            return "MonitorOnlyHookUnavailable";
        case EnforcementStatus::ReplayFailedUipiOrFocus:
            return "ReplayFailedUipiOrFocus";
    }
    return "Unknown";
}

} // namespace csg
