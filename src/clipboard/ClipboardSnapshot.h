#pragma once

#include "common/Constants.h"
#include "common/Types.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace csg {

enum class FindingSeverity : std::uint8_t {
    Warning = 0,
    Critical = 1
};

enum class FindingConfidence : std::uint8_t {
    Low = 0,
    Medium = 1,
    High = 2
};

enum class AnalysisStatus : std::uint8_t {
    Pending = 0,
    Completed = 1,
    Unsupported = 2,
    Failed = 3,
    Cancelled = 4
};

struct Finding {
    std::string ruleId;
    std::string reasonCode;
    std::string displayMessage;
    std::string redactedPreview; // Never contains the full secret.
    FindingSeverity severity = FindingSeverity::Warning;
    FindingConfidence confidence = FindingConfidence::Medium;
    int score = 0;
};

struct ClipboardSnapshot {
    std::uint32_t sequenceNumber = 0;
    std::chrono::system_clock::time_point capturedAtUtc{};
    ClipboardReadStatus readStatus = ClipboardReadStatus::Empty;
    ClipboardFormatFlags formats{};
    std::size_t textLength = 0;
    std::string contentHash; // Keyed HMAC-SHA256 hex digest (per-session ephemeral key).
    std::optional<std::uint32_t> sourceProcessId;
    std::optional<std::wstring> sourceExecutablePath;
    AnalysisStatus analysisStatus = AnalysisStatus::Pending;
    RiskLevel riskLevel = RiskLevel::Unknown;
    int riskScore = 0;
    std::vector<Finding> findings;
    std::string summary;
};

// Ephemeral-key HMAC-SHA256 hasher using Windows CNG (BCrypt).
class SessionHmacHasher {
public:
    SessionHmacHasher();
    explicit SessionHmacHasher(const std::array<std::uint8_t, 32>& explicitKey);

    [[nodiscard]] std::string computeHex(std::string_view data) const;

private:
    std::array<std::uint8_t, 32> key_{};
};

class ClipboardSnapshotService {
public:
    using TextAnalyzer = std::function<void(std::string_view normalizedUtf8, ClipboardSnapshot& snapshot)>;

    explicit ClipboardSnapshotService(std::size_t maxTextBytes = constants::kDefaultMaxTextBytes);
    ClipboardSnapshotService(std::size_t maxTextBytes, const std::array<std::uint8_t, 32>& hmacKey);

    // Normalizes line endings (\r\n and \r -> \n) without mutating the OS clipboard.
    [[nodiscard]] static std::string normalizeTextForAnalysis(std::string_view utf8);

    // Securely zeroes and clears a transient sensitive string buffer.
    static void secureErase(std::string& buffer) noexcept;

    // Builds an immutable ClipboardSnapshot from a raw ClipboardCapture, invokes optional
    // analyzer on normalized transient text, and zeroes raw buffers before returning.
    [[nodiscard]] ClipboardSnapshot createAndAnalyze(
        ClipboardCapture&& capture,
        const TextAnalyzer& analyzer = nullptr) const;

    [[nodiscard]] std::size_t maxTextBytes() const noexcept { return maxTextBytes_; }

private:
    std::size_t maxTextBytes_ = constants::kDefaultMaxTextBytes;
    SessionHmacHasher hasher_;
};

} // namespace csg
