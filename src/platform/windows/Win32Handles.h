#pragma once

#include <Windows.h>

#include <chrono>
#include <thread>
#include <utility>

namespace csg::platform::win {

class UniqueHandle {
public:
    UniqueHandle() noexcept = default;
    explicit UniqueHandle(HANDLE handle) noexcept : handle_(handle) {}
    ~UniqueHandle() { reset(); }

    UniqueHandle(const UniqueHandle&) = delete;
    UniqueHandle& operator=(const UniqueHandle&) = delete;

    UniqueHandle(UniqueHandle&& other) noexcept : handle_(std::exchange(other.handle_, nullptr)) {}
    UniqueHandle& operator=(UniqueHandle&& other) noexcept {
        if (this != &other) {
            reset(std::exchange(other.handle_, nullptr));
        }
        return *this;
    }

    void reset(HANDLE handle = nullptr) noexcept {
        if (isValid()) {
            ::CloseHandle(handle_);
        }
        handle_ = handle;
    }

    [[nodiscard]] HANDLE get() const noexcept { return handle_; }
    [[nodiscard]] bool isValid() const noexcept {
        return handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE;
    }
    explicit operator bool() const noexcept { return isValid(); }

private:
    HANDLE handle_ = nullptr;
};

class UniqueHook {
public:
    UniqueHook() noexcept = default;
    explicit UniqueHook(HHOOK hook) noexcept : hook_(hook) {}
    ~UniqueHook() { reset(); }

    UniqueHook(const UniqueHook&) = delete;
    UniqueHook& operator=(const UniqueHook&) = delete;

    UniqueHook(UniqueHook&& other) noexcept : hook_(std::exchange(other.hook_, nullptr)) {}
    UniqueHook& operator=(UniqueHook&& other) noexcept {
        if (this != &other) {
            reset(std::exchange(other.hook_, nullptr));
        }
        return *this;
    }

    void reset(HHOOK hook = nullptr) noexcept {
        if (hook_ != nullptr) {
            ::UnhookWindowsHookEx(hook_);
        }
        hook_ = hook;
    }

    [[nodiscard]] HHOOK get() const noexcept { return hook_; }
    explicit operator bool() const noexcept { return hook_ != nullptr; }

private:
    HHOOK hook_ = nullptr;
};

class UniqueHwnd {
public:
    UniqueHwnd() noexcept = default;
    explicit UniqueHwnd(HWND hwnd) noexcept : hwnd_(hwnd) {}
    ~UniqueHwnd() { reset(); }

    UniqueHwnd(const UniqueHwnd&) = delete;
    UniqueHwnd& operator=(const UniqueHwnd&) = delete;

    UniqueHwnd(UniqueHwnd&& other) noexcept : hwnd_(std::exchange(other.hwnd_, nullptr)) {}
    UniqueHwnd& operator=(UniqueHwnd&& other) noexcept {
        if (this != &other) {
            reset(std::exchange(other.hwnd_, nullptr));
        }
        return *this;
    }

    void reset(HWND hwnd = nullptr) noexcept {
        if (hwnd_ != nullptr && ::IsWindow(hwnd_)) {
            ::DestroyWindow(hwnd_);
        }
        hwnd_ = hwnd;
    }

    [[nodiscard]] HWND get() const noexcept { return hwnd_; }
    explicit operator bool() const noexcept { return hwnd_ != nullptr; }

private:
    HWND hwnd_ = nullptr;
};

class ClipboardOpenGuard {
public:
    ClipboardOpenGuard(HWND owner, int maxAttempts = 5, std::chrono::milliseconds initialBackoff = std::chrono::milliseconds{10}) noexcept {
        for (int attempt = 0; attempt < maxAttempts; ++attempt) {
            if (::OpenClipboard(owner) != FALSE) {
                opened_ = true;
                return;
            }
            lastError_ = ::GetLastError();
            if (attempt + 1 < maxAttempts) {
                std::this_thread::sleep_for(initialBackoff * (attempt + 1));
            }
        }
    }

    ~ClipboardOpenGuard() {
        if (opened_) {
            ::CloseClipboard();
        }
    }

    ClipboardOpenGuard(const ClipboardOpenGuard&) = delete;
    ClipboardOpenGuard& operator=(const ClipboardOpenGuard&) = delete;

    [[nodiscard]] bool isOpen() const noexcept { return opened_; }
    [[nodiscard]] DWORD lastError() const noexcept { return lastError_; }
    explicit operator bool() const noexcept { return opened_; }

private:
    bool opened_ = false;
    DWORD lastError_ = ERROR_SUCCESS;
};

class GlobalLockGuard {
public:
    explicit GlobalLockGuard(HGLOBAL memory) noexcept : memory_(memory) {
        if (memory_ != nullptr) {
            ptr_ = ::GlobalLock(memory_);
        }
    }

    ~GlobalLockGuard() {
        if (memory_ != nullptr && ptr_ != nullptr) {
            ::GlobalUnlock(memory_);
        }
    }

    GlobalLockGuard(const GlobalLockGuard&) = delete;
    GlobalLockGuard& operator=(const GlobalLockGuard&) = delete;

    [[nodiscard]] const void* data() const noexcept { return ptr_; }
    explicit operator bool() const noexcept { return ptr_ != nullptr; }

private:
    HGLOBAL memory_ = nullptr;
    void* ptr_ = nullptr;
};

} // namespace csg::platform::win
