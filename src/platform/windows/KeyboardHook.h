#pragma once

#include "common/Types.h"
#include "platform/windows/Win32Handles.h"

#include <Windows.h>

#include <cstdint>
#include <functional>

namespace csg::platform::win {

struct PasteIntentEvent {
    PasteShortcut shortcut = PasteShortcut::CtrlV;
    HWND foregroundHwnd = nullptr;
    std::uint32_t foregroundPid = 0;
    std::uint32_t clipboardSequence = 0;
};

class KeyboardHook {
public:
    // Callback runs inside WH_KEYBOARD_LL hook: MUST be minimal, non-blocking,
    // and never call UI/DB/regex. Return true to suppress the keydown event.
    using InterceptPredicate = std::function<bool(const PasteIntentEvent&)>;

    static constexpr ULONG_PTR kSyntheticPasteTag = 0x43534750ULL; // "CSGP"

    KeyboardHook() = default;
    ~KeyboardHook();

    KeyboardHook(const KeyboardHook&) = delete;
    KeyboardHook& operator=(const KeyboardHook&) = delete;

    // Must be called on a thread that pumps Win32 messages.
    [[nodiscard]] bool install(InterceptPredicate predicate);
    void uninstall() noexcept;

    [[nodiscard]] bool isInstalled() const noexcept { return static_cast<bool>(hook_); }
    [[nodiscard]] DWORD lastError() const noexcept { return lastError_; }

    // Sends one controlled synthetic paste tagged with kSyntheticPasteTag.
    // Returns true if SendInput dispatched all events.
    [[nodiscard]] static bool replayPaste(PasteShortcut shortcut) noexcept;

private:
    static LRESULT CALLBACK lowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam);
    [[nodiscard]] bool handleKeyDown(const KBDLLHOOKSTRUCT& kb) noexcept;

    UniqueHook hook_;
    InterceptPredicate predicate_;
    DWORD ownPid_ = 0;
    DWORD lastError_ = ERROR_SUCCESS;
};

} // namespace csg::platform::win
