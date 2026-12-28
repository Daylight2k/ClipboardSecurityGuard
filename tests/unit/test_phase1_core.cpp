#include "clipboard/ClipboardSnapshot.h"
#include "common/AnalysisWorker.h"
#include "common/Logger.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

int g_failures = 0;

void expect(bool condition, const char* expr, int line) {
    if (!condition) {
        std::cerr << "[FAIL] Line " << line << ": " << expr << "\n";
        ++g_failures;
    }
}

#define CSG_EXPECT(cond) expect((cond), #cond, __LINE__)

void testHmacHasher() {
    using csg::SessionHmacHasher;

    const std::array<std::uint8_t, 32> fixedKeyA = {
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
        17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32
    };
    const std::array<std::uint8_t, 32> fixedKeyB = {
        32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20, 19, 18, 17,
        16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1
    };

    SessionHmacHasher hasherA(fixedKeyA);
    SessionHmacHasher hasherB(fixedKeyB);

    const std::string h1 = hasherA.computeHex("hello-world");
    const std::string h2 = hasherA.computeHex("hello-world");
    const std::string h3 = hasherA.computeHex("hello-world!");
    const std::string h4 = hasherB.computeHex("hello-world");

    CSG_EXPECT(h1.size() == 64); // SHA-256 = 32 bytes = 64 hex chars
    CSG_EXPECT(h1 == h2);
    CSG_EXPECT(h1 != h3);
    CSG_EXPECT(h1 != h4);

    // Ephemeral keys across two independent instances must differ.
    SessionHmacHasher eph1;
    SessionHmacHasher eph2;
    CSG_EXPECT(eph1.computeHex("same-input") != eph2.computeHex("same-input"));
}

void testSnapshotNormalizationAndBounds() {
    using namespace csg;

    CSG_EXPECT(ClipboardSnapshotService::normalizeTextForAnalysis("a\r\nb\rc\n") == "a\nb\nc\n");

    ClipboardSnapshotService service(16); // Small 16-byte cap for testing

    // 1. Normal text gets normalized, hashed, analyzed, and input buffer erased.
    {
        ClipboardCapture cap{};
        cap.sequenceNumber = 10;
        cap.status = ClipboardReadStatus::Ok;
        cap.formats.hasUnicodeText = true;
        cap.utf8Text = "line1\r\nline2";
        cap.textByteSize = cap.utf8Text.size();

        std::string observedText;
        ClipboardSnapshot snap = service.createAndAnalyze(
            std::move(cap),
            [&observedText](std::string_view text, ClipboardSnapshot& s) {
                observedText = std::string(text);
                s.riskLevel = RiskLevel::Safe;
                s.riskScore = 0;
            });

        CSG_EXPECT(observedText == "line1\nline2");
        CSG_EXPECT(snap.analysisStatus == AnalysisStatus::Completed);
        CSG_EXPECT(snap.riskLevel == RiskLevel::Safe);
        CSG_EXPECT(snap.contentHash.size() == 64);
        CSG_EXPECT(snap.textLength == 11);
        CSG_EXPECT(cap.utf8Text.empty());
    }

    // 2. Oversized text is NEVER classified as Safe (Rule 11).
    {
        ClipboardCapture cap{};
        cap.sequenceNumber = 11;
        cap.status = ClipboardReadStatus::Ok;
        cap.utf8Text = "01234567890123456789"; // 20 > 16 bytes
        cap.textByteSize = cap.utf8Text.size();

        ClipboardSnapshot snap = service.createAndAnalyze(std::move(cap));
        CSG_EXPECT(snap.analysisStatus == AnalysisStatus::Unsupported);
        CSG_EXPECT(snap.riskLevel == RiskLevel::Unsupported);
        CSG_EXPECT(snap.riskLevel != RiskLevel::Safe);
    }

    // 3. OpenFailed / DecodeFailed / UnsupportedFormatOnly are NEVER Safe.
    for (auto status : {ClipboardReadStatus::OpenFailed, ClipboardReadStatus::DecodeFailed}) {
        ClipboardCapture cap{};
        cap.sequenceNumber = 12;
        cap.status = status;
        ClipboardSnapshot snap = service.createAndAnalyze(std::move(cap));
        CSG_EXPECT(snap.analysisStatus == AnalysisStatus::Failed);
        CSG_EXPECT(snap.riskLevel == RiskLevel::Unknown);
    }
    {
        ClipboardCapture cap{};
        cap.sequenceNumber = 13;
        cap.status = ClipboardReadStatus::UnsupportedFormatOnly;
        cap.formats.hasImage = true;
        ClipboardSnapshot snap = service.createAndAnalyze(std::move(cap));
        CSG_EXPECT(snap.analysisStatus == AnalysisStatus::Unsupported);
        CSG_EXPECT(snap.riskLevel == RiskLevel::Unsupported);
    }

    // 4. Analyzer exception -> Failed & Unknown, never Safe.
    {
        ClipboardCapture cap{};
        cap.sequenceNumber = 14;
        cap.status = ClipboardReadStatus::Ok;
        cap.utf8Text = "short";
        cap.textByteSize = 5;

        ClipboardSnapshot snap = service.createAndAnalyze(
            std::move(cap),
            [](std::string_view, ClipboardSnapshot&) {
                throw std::runtime_error("simulated detector error");
            });
        CSG_EXPECT(snap.analysisStatus == AnalysisStatus::Failed);
        CSG_EXPECT(snap.riskLevel == RiskLevel::Unknown);
    }
}

void testLoggerRedaction() {
    using namespace csg;

    const std::string r1 = Logger::redactForLog("Header: Bearer eyJhbGciOiJIUzI1NiJ9.abc.def");
    CSG_EXPECT(r1.find("eyJhbGci") == std::string::npos);
    CSG_EXPECT(r1.find("[REDACTED]") != std::string::npos);

    const std::string r2 = Logger::redactForLog("Config password=SuperSecretValue123 ok");
    CSG_EXPECT(r2.find("SuperSecretValue123") == std::string::npos);
    CSG_EXPECT(r2.find("password=[REDACTED]") != std::string::npos);

    const std::string r3 = Logger::redactForLog("Key sk-live1234567890abcdef found");
    CSG_EXPECT(r3.find("live1234567890abcdef") == std::string::npos);
    CSG_EXPECT(r3.find("sk-[REDACTED]") != std::string::npos);

    const std::string r4 = Logger::redactForLog(
        "-----BEGIN RSA PRIVATE KEY-----\nMIIEpAIBAAKCAQEA\n-----END RSA PRIVATE KEY-----");
    CSG_EXPECT(r4.find("MIIEpAIBAAKCAQEA") == std::string::npos);
    CSG_EXPECT(r4.find("[PRIVATE KEY CONTENT REDACTED]") != std::string::npos);

    // Verify sink receives redacted line.
    std::string captured;
    auto& logger = Logger::instance();
    logger.setMinLevel(LogLevel::Debug);
    logger.setSink([&captured](LogLevel, std::string_view line) {
        captured = std::string(line);
    });
    logger.warn("TestComp", "Failed with api_key=my_secret_token_999");
    logger.setSink(nullptr);

    CSG_EXPECT(captured.find("my_secret_token_999") == std::string::npos);
    CSG_EXPECT(captured.find("[WARN]") != std::string::npos);
    CSG_EXPECT(captured.find("[TestComp]") != std::string::npos);
}

void testAnalysisWorkerCancellation() {
    using namespace csg;

    AnalysisWorker worker;
    std::mutex resMutex;
    std::condition_variable resCv;
    std::vector<std::uint32_t> completedSeqs;
    std::atomic<bool> firstStarted{false};
    std::atomic<bool> firstSawCancel{false};

    worker.start(
        [&](std::string_view, ClipboardSnapshot& snap, const CancelToken& cancel) {
            if (snap.sequenceNumber == 1) {
                firstStarted.store(true, std::memory_order_release);
                // Simulate slow analysis that polls cancellation token.
                for (int i = 0; i < 100; ++i) {
                    if (cancel.isCancelled()) {
                        firstSawCancel.store(true, std::memory_order_release);
                        snap.analysisStatus = AnalysisStatus::Cancelled;
                        return;
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds{5});
                }
            }
            snap.riskLevel = RiskLevel::Safe;
            snap.riskScore = 0;
        },
        [&](ClipboardSnapshot&& snap) {
            {
                std::lock_guard lock(resMutex);
                completedSeqs.push_back(snap.sequenceNumber);
            }
            resCv.notify_all();
        });

    ClipboardCapture c1{};
    c1.sequenceNumber = 1;
    c1.status = ClipboardReadStatus::Ok;
    c1.utf8Text = "slow-item";
    c1.textByteSize = c1.utf8Text.size();
    worker.submit(std::move(c1));

    // Wait until item 1 is actually executing on worker thread.
    for (int i = 0; i < 100 && !firstStarted.load(std::memory_order_acquire); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    CSG_EXPECT(firstStarted.load(std::memory_order_acquire));

    // Submit item 2 (will be superseded in queue by item 3) and item 3.
    ClipboardCapture c2{};
    c2.sequenceNumber = 2;
    c2.status = ClipboardReadStatus::Ok;
    c2.utf8Text = "superseded-item";
    c2.textByteSize = c2.utf8Text.size();
    worker.submit(std::move(c2));

    ClipboardCapture c3{};
    c3.sequenceNumber = 3;
    c3.status = ClipboardReadStatus::Ok;
    c3.utf8Text = "latest-item";
    c3.textByteSize = c3.utf8Text.size();
    worker.submit(std::move(c3));

    {
        std::unique_lock lock(resMutex);
        const bool ok = resCv.wait_for(lock, std::chrono::seconds{3}, [&]() {
            return !completedSeqs.empty();
        });
        CSG_EXPECT(ok);
    }

    worker.stop();

    CSG_EXPECT(firstSawCancel.load(std::memory_order_acquire));
    CSG_EXPECT(completedSeqs.size() == 1);
    if (!completedSeqs.empty()) {
        CSG_EXPECT(completedSeqs.front() == 3);
    }
    CSG_EXPECT(worker.cancelledCount() >= 1);
}

} // namespace

int main() {
    testHmacHasher();
    testSnapshotNormalizationAndBounds();
    testLoggerRedaction();
    testAnalysisWorkerCancellation();

    if (g_failures == 0) {
        std::cout << "[PASS] All Phase 1 core unit tests passed.\n";
        return 0;
    }

    std::cerr << "[FAIL] " << g_failures << " assertion(s) failed.\n";
    return 1;
}
