#include "enforcement/PasteCoordinator.h"
#include "storage/Database.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>

#include <iostream>
#include <optional>
#include <string>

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

void testEndToEndPasteCoordinator() {
    using namespace csg;
    using namespace csg::enforcement;
    using namespace csg::storage;

    Database db;
    CSG_EXPECT(db.open(":memory:"));

    PasteCoordinator coord(db);
    coord.initialize(false); // Test mode (no system-wide Win32 hooks)
    waitEvents(50);
    CSG_EXPECT(coord.isMonitoring());

    // 0. The running app itself must be auto-added to the trusted apps list.
    {
        const auto trusted = coord.trustedApps();
        CSG_EXPECT(!trusted.empty());
        bool foundSelf = false;
        for (const auto& entry : trusted) {
            if (entry.displayName == "Clipboard Security Guard" && entry.enabled) {
                foundSelf = true;
                break;
            }
        }
        CSG_EXPECT(foundSelf);
    }

    std::optional<ClipboardSnapshot> lastSnap;
    std::optional<PendingPastePrompt> lastPrompt;
    std::uint64_t invalidatedReqId = 0;

    QObject::connect(&coord, &PasteCoordinator::snapshotAnalyzed, [&](const ClipboardSnapshot& s) {
        lastSnap = s;
    });
    QObject::connect(&coord, &PasteCoordinator::confirmationRequested, [&](const PendingPastePrompt& p) {
        lastPrompt = p;
    });
    QObject::connect(&coord, &PasteCoordinator::confirmationInvalidated, [&](std::uint64_t id, const QString&) {
        invalidatedReqId = id;
    });

    // 1. Submit a Critical clipboard payload (contains synthetic password)
    ClipboardCapture cap1{};
    cap1.sequenceNumber = 500;
    cap1.status = ClipboardReadStatus::Ok;
    cap1.formats.hasUnicodeText = true;
    cap1.utf8Text = "db_password=MegaSecretIntegrationValue9876";
    cap1.textByteSize = cap1.utf8Text.size();
    coord.simulateClipboardCaptureForTest(std::move(cap1));
    waitEvents(150);

    CSG_EXPECT(lastSnap.has_value());
    if (lastSnap.has_value()) {
        CSG_EXPECT(lastSnap->riskLevel == RiskLevel::Critical);
        CSG_EXPECT(lastSnap->sequenceNumber == 500);
    }

    // 2. Simulate paste intent into an external app (chrome.exe) -> must request confirmation
    ProcessIdentity extApp{};
    extApp.processId = 4321;
    extApp.windowHandle = 0x9999;
    extApp.executableName = L"chrome.exe";
    extApp.executablePath = L"C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe";
    extApp.normalizedPath = L"c:\\program files\\google\\chrome\\application\\chrome.exe";
    extApp.resolved = true;

    platform::win::PasteIntentEvent pasteEvt{};
    pasteEvt.shortcut = PasteShortcut::CtrlV;
    pasteEvt.clipboardSequence = 500;
    pasteEvt.foregroundPid = 4321;
    pasteEvt.foregroundHwnd = reinterpret_cast<HWND>(extApp.windowHandle);

    coord.simulatePasteIntentForTest(pasteEvt, extApp);
    waitEvents(50);

    CSG_EXPECT(lastPrompt.has_value());
    if (lastPrompt.has_value()) {
        CSG_EXPECT(lastPrompt->prominent);
        // Cancel paste -> should record redacted CancelledByUser event
        coord.resolveConfirmation(lastPrompt->requestId, ConfirmationChoice::Cancel);
    }
    waitEvents(50);

    auto events = coord.eventRepository().recentEvents(10);
    CSG_EXPECT(!events.empty());
    for (const auto& ev : events) {
        CSG_EXPECT(ev.detailsRedacted.find("MegaSecretIntegrationValue9876") == std::string::npos);
    }

    // 3. Simulate paste intent, then change clipboard while prompt is open -> must invalidate!
    lastPrompt.reset();
    invalidatedReqId = 0;
    coord.simulatePasteIntentForTest(pasteEvt, extApp);
    waitEvents(50);
    CSG_EXPECT(lastPrompt.has_value());
    const std::uint64_t pendingId = lastPrompt ? lastPrompt->requestId : 0;

    ClipboardCapture cap2{};
    cap2.sequenceNumber = 501;
    cap2.status = ClipboardReadStatus::Ok;
    cap2.utf8Text = "harmless plain text";
    cap2.textByteSize = cap2.utf8Text.size();
    coord.simulateClipboardCaptureForTest(std::move(cap2));
    waitEvents(150);

    CSG_EXPECT(invalidatedReqId == pendingId && pendingId != 0);

    // 4. Test TrustAndAllowOnce flow: trust app, then next paste into it should NOT prompt
    ClipboardCapture cap3{};
    cap3.sequenceNumber = 502;
    cap3.status = ClipboardReadStatus::Ok;
    cap3.utf8Text = "Authorization: Bearer abcdefghijklmnopqrstuvwxyz123456";
    cap3.textByteSize = cap3.utf8Text.size();
    coord.simulateClipboardCaptureForTest(std::move(cap3));
    waitEvents(150);

    pasteEvt.clipboardSequence = 502;
    lastPrompt.reset();
    coord.simulatePasteIntentForTest(pasteEvt, extApp);
    waitEvents(50);
    CSG_EXPECT(lastPrompt.has_value());
    if (lastPrompt.has_value()) {
        coord.resolveConfirmation(lastPrompt->requestId, ConfirmationChoice::TrustAndAllowOnce);
    }
    waitEvents(50);

    // Verify chrome.exe is now trusted, so pasting again does NOT trigger a prompt
    lastPrompt.reset();
    coord.simulatePasteIntentForTest(pasteEvt, extApp);
    waitEvents(50);
    CSG_EXPECT(!lastPrompt.has_value());

    // 5. Local test sandbox
    const auto sample = coord.analyzeSampleText("password=AnotherSecretValue5555");
    CSG_EXPECT(sample.riskLevel == RiskLevel::Critical);
    for (const auto& f : sample.findings) {
        CSG_EXPECT(f.redactedPreview.find("AnotherSecretValue5555") == std::string::npos);
    }

    // 6. CopyGuard mode: flagged copy triggers immediate CopyGuard prompt,
    //    oversized payload triggers monitorOnlyAlert instead of blocking.
    CSG_EXPECT(coord.setProtectionMode(policy::ProtectionMode::CopyGuard));
    CSG_EXPECT(coord.protectionMode() == policy::ProtectionMode::CopyGuard);

    lastPrompt.reset();
    ClipboardCapture cap4{};
    cap4.sequenceNumber = 600;
    cap4.status = ClipboardReadStatus::Ok;
    cap4.formats.hasUnicodeText = true;
    cap4.utf8Text = "db_password=CopyGuardSecretTest999";
    cap4.textByteSize = cap4.utf8Text.size();
    coord.simulateClipboardCaptureForTest(std::move(cap4));
    waitEvents(150);

    CSG_EXPECT(lastPrompt.has_value());
    if (lastPrompt.has_value()) {
        CSG_EXPECT(lastPrompt->isCopyGuard);
        CSG_EXPECT(lastPrompt->prominent);
        // Approve & restore copy -> must NOT re-prompt when restored clipboard fires WM_CLIPBOARDUPDATE!
        coord.resolveConfirmation(lastPrompt->requestId, ConfirmationChoice::AllowOnce);
    }
    waitEvents(50);

    // Simulate OS firing WM_CLIPBOARDUPDATE for the restored text with a bumped sequence number
    lastPrompt.reset();
    ClipboardCapture cap4Restored{};
    cap4Restored.sequenceNumber = 602;
    cap4Restored.status = ClipboardReadStatus::Ok;
    cap4Restored.formats.hasUnicodeText = true;
    cap4Restored.utf8Text = "db_password=CopyGuardSecretTest999";
    cap4Restored.textByteSize = cap4Restored.utf8Text.size();
    coord.simulateClipboardCaptureForTest(std::move(cap4Restored));
    waitEvents(150);
    CSG_EXPECT(!lastPrompt.has_value());

    bool sawUnsupportedNotice = false;
    QObject::connect(&coord, &PasteCoordinator::monitorOnlyAlert, [&](const QString&, const QString&) {
        sawUnsupportedNotice = true;
    });
    ClipboardCapture capBig{};
    capBig.sequenceNumber = 601;
    capBig.status = ClipboardReadStatus::TooLarge;
    capBig.textByteSize = 5 * 1024 * 1024;
    coord.simulateClipboardCaptureForTest(std::move(capBig));
    waitEvents(150);
    CSG_EXPECT(sawUnsupportedNotice);

    coord.shutdown();
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    testEndToEndPasteCoordinator();

    if (g_failures == 0) {
        std::cout << "[PASS] All Phase 4-5 coordinator integration tests passed.\n";
        return 0;
    }

    std::cerr << "[FAIL] " << g_failures << " assertion(s) failed.\n";
    return 1;
}
