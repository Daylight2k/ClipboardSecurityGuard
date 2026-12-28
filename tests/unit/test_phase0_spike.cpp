#include "common/Types.h"
#include "enforcement/ApprovalToken.h"
#include "platform/windows/ClipboardListener.h"
#include "platform/windows/ForegroundProcessResolver.h"

#include <Windows.h>

#include <chrono>
#include <iostream>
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

void testPathNormalization() {
    using csg::platform::win::ForegroundProcessResolver;

    CSG_EXPECT(ForegroundProcessResolver::normalizeExecutablePath(L"C:/Program Files/App//App.EXE") ==
               L"c:\\program files\\app\\app.exe");
    CSG_EXPECT(ForegroundProcessResolver::normalizeExecutablePath(L"\\\\?\\C:\\Windows\\System32\\notepad.exe") ==
               L"c:\\windows\\system32\\notepad.exe");
    CSG_EXPECT(ForegroundProcessResolver::normalizeExecutablePath(L"\\\\Server\\Share\\Tool.EXE") ==
               L"\\\\server\\share\\tool.exe");
    CSG_EXPECT(ForegroundProcessResolver::normalizeExecutablePath(L"").empty());

    CSG_EXPECT(ForegroundProcessResolver::extractExecutableName(L"C:\\Windows\\notepad.exe") == L"notepad.exe");
    CSG_EXPECT(ForegroundProcessResolver::extractExecutableName(L"notepad.exe") == L"notepad.exe");
    CSG_EXPECT(ForegroundProcessResolver::extractExecutableName(L"").empty());
}

void testSelfProcessResolution() {
    using csg::platform::win::ForegroundProcessResolver;

    const auto selfPid = static_cast<std::uint32_t>(::GetCurrentProcessId());
    const auto id = ForegroundProcessResolver::resolveProcessId(selfPid);

    CSG_EXPECT(id.resolved);
    CSG_EXPECT(!id.isUnknown());
    CSG_EXPECT(id.processId == selfPid);
    CSG_EXPECT(!id.executablePath.empty());
    CSG_EXPECT(!id.normalizedPath.empty());
    CSG_EXPECT(id.executableName.find(L"csg_phase0_tests") != std::wstring::npos);
}

void testApprovalTokenLifecycle() {
    using namespace csg;
    using namespace csg::enforcement;

    const auto t0 = ApprovalToken::Clock::now();

    ApprovalContext baseCtx{};
    baseCtx.clipboardSequence = 42;
    baseCtx.contentFingerprint = "abc123";
    baseCtx.destinationPid = 1001;
    baseCtx.destinationNormalizedPath = L"c:\\windows\\notepad.exe";
    baseCtx.destinationHwnd = 0x1234;

    // 1. Valid single-use approval succeeds once, then cannot be reused.
    {
        ApprovalToken token(baseCtx, t0, std::chrono::milliseconds{5000});
        CSG_EXPECT(token.isActive(t0 + std::chrono::milliseconds{1000}));
        CSG_EXPECT(token.validateAndConsume(baseCtx, t0 + std::chrono::milliseconds{1000}) ==
                   EnforcementStatus::ApprovedReplayed);
        CSG_EXPECT(token.isConsumed());
        CSG_EXPECT(!token.isActive(t0 + std::chrono::milliseconds{1001}));
        CSG_EXPECT(token.validateAndConsume(baseCtx, t0 + std::chrono::milliseconds{1001}) ==
                   EnforcementStatus::InvalidatedExpired);
    }

    // 2. Clipboard sequence change invalidates approval.
    {
        ApprovalToken token(baseCtx, t0, std::chrono::milliseconds{5000});
        ApprovalContext changed = baseCtx;
        changed.clipboardSequence = 43;
        CSG_EXPECT(token.validateAndConsume(changed, t0 + std::chrono::milliseconds{500}) ==
                   EnforcementStatus::InvalidatedClipboardChanged);
        CSG_EXPECT(!token.isConsumed());
    }

    // 3. Content fingerprint change invalidates approval even if sequence matched.
    {
        ApprovalToken token(baseCtx, t0, std::chrono::milliseconds{5000});
        ApprovalContext changed = baseCtx;
        changed.contentFingerprint = "different";
        CSG_EXPECT(token.validateAndConsume(changed, t0 + std::chrono::milliseconds{500}) ==
                   EnforcementStatus::InvalidatedClipboardChanged);
    }

    // 4. Destination change invalidates approval.
    {
        ApprovalToken token(baseCtx, t0, std::chrono::milliseconds{5000});
        ApprovalContext changed = baseCtx;
        changed.destinationPid = 2002;
        CSG_EXPECT(token.validateAndConsume(changed, t0 + std::chrono::milliseconds{500}) ==
                   EnforcementStatus::InvalidatedDestinationChanged);
    }

    // 5. Expiry invalidates approval.
    {
        ApprovalToken token(baseCtx, t0, std::chrono::milliseconds{5000});
        CSG_EXPECT(token.validateAndConsume(baseCtx, t0 + std::chrono::milliseconds{5001}) ==
                   EnforcementStatus::InvalidatedExpired);
    }
}

void testClipboardSequenceRead() {
    // Sequence number call should succeed without throwing or modifying clipboard.
    const auto seq = csg::platform::win::ClipboardListener::currentSequenceNumber();
    (void)seq;
    CSG_EXPECT(true);
}

} // namespace

int main() {
    testPathNormalization();
    testSelfProcessResolution();
    testApprovalTokenLifecycle();
    testClipboardSequenceRead();

    if (g_failures == 0) {
        std::cout << "[PASS] All Phase 0 unit tests passed.\n";
        return 0;
    }

    std::cerr << "[FAIL] " << g_failures << " assertion(s) failed.\n";
    return 1;
}
