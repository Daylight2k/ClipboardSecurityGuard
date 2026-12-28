#include "platform/windows/ClipboardListener.h"
#include "platform/windows/ForegroundProcessResolver.h"
#include "platform/windows/KeyboardHook.h"

#include <Windows.h>

#include <iostream>

namespace {

int g_failures = 0;

void expect(bool condition, const char* expr, int line) {
    if (!condition) {
        std::cerr << "[FAIL] Line " << line << ": " << expr << "\n";
        ++g_failures;
    }
}

#define CSG_EXPECT(cond) expect((cond), #cond, __LINE__)

void pumpMessagesBriefly() {
    MSG msg{};
    while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE) != FALSE) {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
}

void testClipboardListenerStartStop() {
    using csg::platform::win::ClipboardListener;

    ClipboardListener listener;
    CSG_EXPECT(!listener.isRunning());

    const bool started = listener.start([](csg::ClipboardCapture&&) {});
    CSG_EXPECT(started);
    CSG_EXPECT(listener.isRunning());
    CSG_EXPECT(listener.hwnd() != nullptr);

    // Resolve our own hidden listener window via ForegroundProcessResolver.
    const auto id = csg::platform::win::ForegroundProcessResolver::resolveWindow(listener.hwnd());
    CSG_EXPECT(id.resolved);
    CSG_EXPECT(id.processId == static_cast<std::uint32_t>(::GetCurrentProcessId()));
    CSG_EXPECT(!id.normalizedPath.empty());

    pumpMessagesBriefly();

    listener.stop();
    CSG_EXPECT(!listener.isRunning());
    CSG_EXPECT(listener.hwnd() == nullptr);
}

void testKeyboardHookInstallUninstall() {
    using csg::platform::win::KeyboardHook;

    KeyboardHook hook;
    CSG_EXPECT(!hook.isInstalled());

    const bool installed = hook.install([](const csg::platform::win::PasteIntentEvent&) {
        return false;
    });
    CSG_EXPECT(installed);
    CSG_EXPECT(hook.isInstalled());

    pumpMessagesBriefly();

    hook.uninstall();
    CSG_EXPECT(!hook.isInstalled());
}

} // namespace

int main() {
    testClipboardListenerStartStop();
    testKeyboardHookInstallUninstall();

    if (g_failures == 0) {
        std::cout << "[PASS] All Phase 0 Win32 integration tests passed.\n";
        return 0;
    }

    std::cerr << "[FAIL] " << g_failures << " assertion(s) failed.\n";
    return 1;
}