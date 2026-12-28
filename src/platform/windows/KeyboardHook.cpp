#include "platform/windows/KeyboardHook.h"

#include <atomic>
#include <vector>

namespace csg::platform::win {

namespace {

std::atomic<KeyboardHook*> g_activeHook{nullptr};

bool isKeyDownAsync(int vk) noexcept {
    return (::GetAsyncKeyState(vk) & 0x8000) != 0;
}

INPUT makeKeyInput(WORD vk, bool keyUp) noexcept {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = keyUp ? KEYEVENTF_KEYUP : 0;
    in.ki.dwExtraInfo = KeyboardHook::kSyntheticPasteTag;
    return in;
}

} // namespace

KeyboardHook::~KeyboardHook() {
    uninstall();
}

bool KeyboardHook::install(InterceptPredicate predicate) {
    uninstall();
    lastError_ = ERROR_SUCCESS;
    ownPid_ = ::GetCurrentProcessId();
    predicate_ = std::move(predicate);

    g_activeHook.store(this, std::memory_order_release);

    HHOOK rawHook = ::SetWindowsHookExW(
        WH_KEYBOARD_LL,
        &KeyboardHook::lowLevelKeyboardProc,
        ::GetModuleHandleW(nullptr),
        0);

    if (rawHook == nullptr) {
        lastError_ = ::GetLastError();
        g_activeHook.store(nullptr, std::memory_order_release);
        predicate_ = nullptr;
        return false;
    }

    hook_.reset(rawHook);
    return true;
}

void KeyboardHook::uninstall() noexcept {
    if (g_activeHook.load(std::memory_order_acquire) == this) {
        g_activeHook.store(nullptr, std::memory_order_release);
    }
    hook_.reset();
    predicate_ = nullptr;
}

bool KeyboardHook::replayPaste(PasteShortcut shortcut) noexcept {
    std::vector<INPUT> inputs;
    inputs.reserve(8);

    // Ensure Shift/Alt/Ctrl state is clean before injecting the target shortcut.
    if (shortcut == PasteShortcut::CtrlV) {
        const bool ctrlAlreadyDown = isKeyDownAsync(VK_CONTROL);
        const bool shiftDown = isKeyDownAsync(VK_SHIFT);
        if (shiftDown) {
            inputs.push_back(makeKeyInput(VK_SHIFT, true));
        }
        if (!ctrlAlreadyDown) {
            inputs.push_back(makeKeyInput(VK_CONTROL, false));
        }
        inputs.push_back(makeKeyInput('V', false));
        inputs.push_back(makeKeyInput('V', true));
        if (!ctrlAlreadyDown) {
            inputs.push_back(makeKeyInput(VK_CONTROL, true));
        }
    } else {
        const bool shiftAlreadyDown = isKeyDownAsync(VK_SHIFT);
        const bool ctrlDown = isKeyDownAsync(VK_CONTROL);
        if (ctrlDown) {
            inputs.push_back(makeKeyInput(VK_CONTROL, true));
        }
        if (!shiftAlreadyDown) {
            inputs.push_back(makeKeyInput(VK_SHIFT, false));
        }
        inputs.push_back(makeKeyInput(VK_INSERT, false));
        inputs.push_back(makeKeyInput(VK_INSERT, true));
        if (!shiftAlreadyDown) {
            inputs.push_back(makeKeyInput(VK_SHIFT, true));
        }
    }

    const UINT sent = ::SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    return sent == inputs.size();
}

LRESULT CALLBACK KeyboardHook::lowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION && (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN)) {
        auto* self = g_activeHook.load(std::memory_order_acquire);
        if (self != nullptr && lParam != 0) {
            const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
            if (self->handleKeyDown(*kb)) {
                return 1; // Suppress this paste keydown.
            }
        }
    }
    return ::CallNextHookEx(nullptr, nCode, wParam, lParam);
}

bool KeyboardHook::handleKeyDown(const KBDLLHOOKSTRUCT& kb) noexcept {
    // Pass through our own controlled synthetic replay immediately.
    if (kb.dwExtraInfo == kSyntheticPasteTag) {
        return false;
    }

    // Do not log or inspect general keystrokes; check only Ctrl+V and Shift+Insert.
    std::optional<PasteShortcut> detected;
    if (kb.vkCode == 'V') {
        const bool ctrlDown = isKeyDownAsync(VK_CONTROL);
        const bool altDown = isKeyDownAsync(VK_MENU);
        const bool winDown = isKeyDownAsync(VK_LWIN) || isKeyDownAsync(VK_RWIN);
        if (ctrlDown && !altDown && !winDown) {
            detected = PasteShortcut::CtrlV;
        }
    } else if (kb.vkCode == VK_INSERT) {
        const bool shiftDown = isKeyDownAsync(VK_SHIFT);
        const bool ctrlDown = isKeyDownAsync(VK_CONTROL);
        const bool altDown = isKeyDownAsync(VK_MENU);
        const bool winDown = isKeyDownAsync(VK_LWIN) || isKeyDownAsync(VK_RWIN);
        if (shiftDown && !ctrlDown && !altDown && !winDown) {
            detected = PasteShortcut::ShiftInsert;
        }
    }

    if (!detected.has_value()) {
        return false;
    }

    HWND fg = ::GetForegroundWindow();
    DWORD fgPid = 0;
    if (fg != nullptr) {
        ::GetWindowThreadProcessId(fg, &fgPid);
    }

    // Never intercept pastes targeting our own process / confirmation dialog.
    if (fgPid == ownPid_) {
        return false;
    }

    if (!predicate_) {
        return false;
    }

    PasteIntentEvent evt{};
    evt.shortcut = *detected;
    evt.foregroundHwnd = fg;
    evt.foregroundPid = static_cast<std::uint32_t>(fgPid);
    evt.clipboardSequence = static_cast<std::uint32_t>(::GetClipboardSequenceNumber());

    try {
        return predicate_(evt);
    } catch (...) {
        // Fail-safe: never crash the system keyboard hook.
        return false;
    }
}

} // namespace csg::platform::win
