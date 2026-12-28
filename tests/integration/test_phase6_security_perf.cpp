#include "analysis/RiskEngine.h"
#include "analysis/RuleEngine.h"
#include "common/Logger.h"
#include "enforcement/PasteCoordinator.h"
#include "storage/Database.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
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

void waitEvents(int ms = 120) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

std::string readFileBytes(const std::filesystem::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

void testZeroRawSecretsInSqliteAndLogs() {
    using namespace csg;
    using namespace csg::enforcement;
    using namespace csg::storage;

    const auto tempDir = std::filesystem::temp_directory_path() / "csg_phase6_sec_test";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);

    const auto dbPath = tempDir / "audit.db";
    const auto logPath = tempDir / "audit.log";

    const std::string kUniqueSecret1 = "UniqueAuditSecretPassword_948172635";
    const std::string kUniqueSecret2 = "sk-UniqueAuditOpenAiToken_5566778899AABB";
    const std::string kUniqueSecret3 = "MIIEowIBAAKCAQEA_UniquePemBody_77112233";

    Logger::instance().setMinLevel(LogLevel::Debug);
    CSG_EXPECT(Logger::instance().setLogFile(logPath));

    {
        Database db;
        CSG_EXPECT(db.open(dbPath));

        PasteCoordinator coord(db);
        coord.initialize(false);
        waitEvents(40);

        const std::vector<std::string> payloads = {
            "db_password=" + kUniqueSecret1,
            "api_key=" + kUniqueSecret2,
            "-----BEGIN RSA PRIVATE KEY-----\n" + kUniqueSecret3 + "\n-----END RSA PRIVATE KEY-----"
        };

        std::uint32_t seq = 900;
        for (const auto& payload : payloads) {
            ClipboardCapture cap{};
            cap.sequenceNumber = ++seq;
            cap.status = ClipboardReadStatus::Ok;
            cap.formats.hasUnicodeText = true;
            cap.utf8Text = payload;
            cap.textByteSize = payload.size();
            coord.simulateClipboardCaptureForTest(std::move(cap));
            waitEvents(80);

            // Also test defensive logger directly
            Logger::instance().info("SecAudit", "Simulated log with " + payload);
        }

        coord.shutdown();
        db.close();
    }

    Logger::instance().clearLogFile();

    // Scan raw binary bytes of SQLite DB file AND log file to prove NO secret was persisted!
    const std::string dbBytes = readFileBytes(dbPath);
    const std::string logBytes = readFileBytes(logPath);

    CSG_EXPECT(!dbBytes.empty());
    CSG_EXPECT(!logBytes.empty());

    for (const auto& secret : {kUniqueSecret1, kUniqueSecret2, kUniqueSecret3}) {
        CSG_EXPECT(dbBytes.find(secret) == std::string::npos);
        CSG_EXPECT(logBytes.find(secret) == std::string::npos);
    }

    std::filesystem::remove_all(tempDir, ec);
}

void testPerformanceTargets() {
    using namespace csg::analysis;

    RuleEngine engine;
    RiskEngine risk;

    // 1. Typical clipboard text (< 50 ms target)
    const std::string typical =
        "Authorization: Bearer abcdefghijklmnopqrstuvwxyz1234567890\n"
        "Host: build01.corp\n"
        "IP: 10.10.20.30\n";

    const auto t0 = std::chrono::steady_clock::now();
    auto f1 = engine.analyze(typical);
    auto r1 = risk.evaluate(f1);
    const auto typicalMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();

    std::cout << "[PERF] Typical text analysis: " << typicalMs << " ms (score=" << r1.score << ")\n";
    CSG_EXPECT(typicalMs < 50);

    // 2. 1 MiB text (< 250 ms target in Release; generous margin in Debug)
    std::string oneMib;
    oneMib.reserve(1024 * 1024);
    const std::string line = "INFO 2026-12-28 service=gateway path=/v1/orders latency=14ms ok=true\n";
    while (oneMib.size() + line.size() < 1024 * 1024) {
        oneMib.append(line);
    }

    const auto t1 = std::chrono::steady_clock::now();
    auto f2 = engine.analyze(oneMib);
    const auto oneMibMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t1).count();

    std::cout << "[PERF] 1 MiB text analysis: " << oneMibMs << " ms\n";
    CSG_EXPECT(f2.empty());
#ifdef NDEBUG
    CSG_EXPECT(oneMibMs < 250);
#else
    CSG_EXPECT(oneMibMs < 1500);
#endif
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    testZeroRawSecretsInSqliteAndLogs();
    testPerformanceTargets();

    if (g_failures == 0) {
        std::cout << "[PASS] All Phase 6 security and performance tests passed.\n";
        return 0;
    }

    std::cerr << "[FAIL] " << g_failures << " assertion(s) failed.\n";
    return 1;
}
