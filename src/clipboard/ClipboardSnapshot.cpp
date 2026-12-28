#include "clipboard/ClipboardSnapshot.h"

#include <Windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace csg {

namespace {

class UniqueBCryptAlg {
public:
    UniqueBCryptAlg() noexcept = default;
    explicit UniqueBCryptAlg(BCRYPT_ALG_HANDLE handle) noexcept : handle_(handle) {}
    ~UniqueBCryptAlg() { reset(); }

    UniqueBCryptAlg(const UniqueBCryptAlg&) = delete;
    UniqueBCryptAlg& operator=(const UniqueBCryptAlg&) = delete;

    void reset(BCRYPT_ALG_HANDLE handle = nullptr) noexcept {
        if (handle_ != nullptr) {
            ::BCryptCloseAlgorithmProvider(handle_, 0);
        }
        handle_ = handle;
    }

    [[nodiscard]] BCRYPT_ALG_HANDLE get() const noexcept { return handle_; }
    [[nodiscard]] BCRYPT_ALG_HANDLE* put() noexcept { return &handle_; }

private:
    BCRYPT_ALG_HANDLE handle_ = nullptr;
};

class UniqueBCryptHash {
public:
    UniqueBCryptHash() noexcept = default;
    explicit UniqueBCryptHash(BCRYPT_HASH_HANDLE handle) noexcept : handle_(handle) {}
    ~UniqueBCryptHash() { reset(); }

    UniqueBCryptHash(const UniqueBCryptHash&) = delete;
    UniqueBCryptHash& operator=(const UniqueBCryptHash&) = delete;

    void reset(BCRYPT_HASH_HANDLE handle = nullptr) noexcept {
        if (handle_ != nullptr) {
            ::BCryptDestroyHash(handle_);
        }
        handle_ = handle;
    }

    [[nodiscard]] BCRYPT_HASH_HANDLE get() const noexcept { return handle_; }
    [[nodiscard]] BCRYPT_HASH_HANDLE* put() noexcept { return &handle_; }

private:
    BCRYPT_HASH_HANDLE handle_ = nullptr;
};

std::string bytesToHex(const std::vector<std::uint8_t>& bytes) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (std::uint8_t b : bytes) {
        oss << std::setw(2) << static_cast<unsigned int>(b);
    }
    return oss.str();
}

} // namespace

SessionHmacHasher::SessionHmacHasher() {
    const NTSTATUS status = ::BCryptGenRandom(
        nullptr,
        key_.data(),
        static_cast<ULONG>(key_.size()),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (!BCRYPT_SUCCESS(status)) {
        // Fallback deterministic entropy if CNG RNG ever fails (should not happen on Windows 10/11).
        const auto seed = static_cast<std::uint64_t>(::GetTickCount64()) ^
                          (static_cast<std::uint64_t>(::GetCurrentProcessId()) << 32);
        for (std::size_t i = 0; i < key_.size(); ++i) {
            key_[i] = static_cast<std::uint8_t>((seed >> ((i % 8) * 8)) ^ (i * 31));
        }
    }
}

SessionHmacHasher::SessionHmacHasher(const std::array<std::uint8_t, 32>& explicitKey)
    : key_(explicitKey) {}

std::string SessionHmacHasher::computeHex(std::string_view data) const {
    UniqueBCryptAlg alg;
    if (!BCRYPT_SUCCESS(::BCryptOpenAlgorithmProvider(
            alg.put(),
            BCRYPT_SHA256_ALGORITHM,
            nullptr,
            BCRYPT_ALG_HANDLE_HMAC_FLAG))) {
        return {};
    }

    DWORD hashObjectSize = 0;
    DWORD cbData = 0;
    if (!BCRYPT_SUCCESS(::BCryptGetProperty(
            alg.get(),
            BCRYPT_OBJECT_LENGTH,
            reinterpret_cast<PUCHAR>(&hashObjectSize),
            sizeof(DWORD),
            &cbData,
            0))) {
        return {};
    }

    DWORD hashLength = 0;
    if (!BCRYPT_SUCCESS(::BCryptGetProperty(
            alg.get(),
            BCRYPT_HASH_LENGTH,
            reinterpret_cast<PUCHAR>(&hashLength),
            sizeof(DWORD),
            &cbData,
            0))) {
        return {};
    }

    std::vector<std::uint8_t> hashObject(hashObjectSize);
    std::vector<std::uint8_t> digest(hashLength);

    UniqueBCryptHash hash;
    if (!BCRYPT_SUCCESS(::BCryptCreateHash(
            alg.get(),
            hash.put(),
            hashObject.data(),
            static_cast<ULONG>(hashObject.size()),
            const_cast<PUCHAR>(key_.data()),
            static_cast<ULONG>(key_.size()),
            0))) {
        return {};
    }

    if (!data.empty()) {
        if (!BCRYPT_SUCCESS(::BCryptHashData(
                hash.get(),
                const_cast<PUCHAR>(reinterpret_cast<const std::uint8_t*>(data.data())),
                static_cast<ULONG>(data.size()),
                0))) {
            return {};
        }
    }

    if (!BCRYPT_SUCCESS(::BCryptFinishHash(
            hash.get(),
            digest.data(),
            static_cast<ULONG>(digest.size()),
            0))) {
        return {};
    }

    return bytesToHex(digest);
}

ClipboardSnapshotService::ClipboardSnapshotService(std::size_t maxTextBytes)
    : maxTextBytes_(maxTextBytes) {}

ClipboardSnapshotService::ClipboardSnapshotService(
    std::size_t maxTextBytes,
    const std::array<std::uint8_t, 32>& hmacKey)
    : maxTextBytes_(maxTextBytes), hasher_(hmacKey) {}

std::string ClipboardSnapshotService::normalizeTextForAnalysis(std::string_view utf8) {
    std::string out;
    out.reserve(utf8.size());

    for (std::size_t i = 0; i < utf8.size(); ++i) {
        const char c = utf8[i];
        if (c == '\r') {
            out.push_back('\n');
            if (i + 1 < utf8.size() && utf8[i + 1] == '\n') {
                ++i; // Collapse CRLF -> LF
            }
        } else {
            out.push_back(c);
        }
    }
    return out;
}

void ClipboardSnapshotService::secureErase(std::string& buffer) noexcept {
    if (!buffer.empty()) {
        ::SecureZeroMemory(buffer.data(), buffer.size());
        buffer.clear();
        buffer.shrink_to_fit();
    }
}

ClipboardSnapshot ClipboardSnapshotService::createAndAnalyze(
    ClipboardCapture&& capture,
    const TextAnalyzer& analyzer) const {
    struct CaptureScrubber {
        ClipboardCapture& cap;
        ~CaptureScrubber() { ClipboardSnapshotService::secureErase(cap.utf8Text); }
    } scrubber{capture};

    ClipboardSnapshot snapshot{};
    snapshot.sequenceNumber = capture.sequenceNumber;
    snapshot.capturedAtUtc = capture.capturedAtUtc;
    snapshot.readStatus = capture.status;
    snapshot.formats = capture.formats;
    snapshot.textLength = capture.textByteSize;

    if (capture.sourceProcess.has_value()) {
        if (capture.sourceProcess->processId != 0) {
            snapshot.sourceProcessId = capture.sourceProcess->processId;
        }
        if (capture.sourceProcess->resolved && !capture.sourceProcess->executablePath.empty()) {
            snapshot.sourceExecutablePath = capture.sourceProcess->executablePath;
        }
    }

    // Rule 11: Never classify an analysis failure or unsupported payload as Safe.
    switch (capture.status) {
        case ClipboardReadStatus::TooLarge:
            snapshot.analysisStatus = AnalysisStatus::Unsupported;
            snapshot.riskLevel = RiskLevel::Unsupported;
            snapshot.summary = "Clipboard content exceeds configured maximum text size";
            return snapshot;

        case ClipboardReadStatus::UnsupportedFormatOnly:
            snapshot.analysisStatus = AnalysisStatus::Unsupported;
            snapshot.riskLevel = RiskLevel::Unsupported;
            snapshot.summary = "Clipboard contains only non-text or unsupported formats";
            return snapshot;

        case ClipboardReadStatus::OpenFailed:
        case ClipboardReadStatus::DecodeFailed:
            snapshot.analysisStatus = AnalysisStatus::Failed;
            snapshot.riskLevel = RiskLevel::Unknown;
            snapshot.summary = "Clipboard could not be read or decoded reliably";
            return snapshot;

        case ClipboardReadStatus::Empty:
            snapshot.analysisStatus = AnalysisStatus::Completed;
            snapshot.riskLevel = RiskLevel::Safe;
            snapshot.riskScore = 0;
            snapshot.summary = "Clipboard is empty";
            return snapshot;

        case ClipboardReadStatus::Ok:
            break;
    }

    if (capture.utf8Text.size() > maxTextBytes_) {
        snapshot.analysisStatus = AnalysisStatus::Unsupported;
        snapshot.riskLevel = RiskLevel::Unsupported;
        snapshot.summary = "Clipboard content exceeds configured maximum text size";
        return snapshot;
    }

    std::string normalized = normalizeTextForAnalysis(capture.utf8Text);
    struct NormalizedScrubber {
        std::string& buf;
        ~NormalizedScrubber() { ClipboardSnapshotService::secureErase(buf); }
    } normScrubber{normalized};

    snapshot.textLength = normalized.size();
    snapshot.contentHash = hasher_.computeHex(normalized);

    if (analyzer) {
        try {
            analyzer(normalized, snapshot);
            if (snapshot.analysisStatus == AnalysisStatus::Pending) {
                snapshot.analysisStatus = AnalysisStatus::Completed;
            }
        } catch (...) {
            snapshot.analysisStatus = AnalysisStatus::Failed;
            snapshot.riskLevel = RiskLevel::Unknown;
            snapshot.findings.clear();
            snapshot.summary = "Analysis failed with an unexpected exception";
        }
    } else {
        snapshot.analysisStatus = AnalysisStatus::Completed;
        snapshot.riskLevel = RiskLevel::Safe;
        snapshot.riskScore = 0;
        snapshot.summary = "Captured snapshot (no analyzer attached)";
    }

    return snapshot;
}

} // namespace csg
