#include "platform/windows/ClipboardListener.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <string>
#include <vector>

namespace csg::platform::win {

namespace {

constexpr wchar_t kListenerWindowClass[] = L"CSG_ClipboardListenerWindow_V1";

std::string wideToUtf8(const wchar_t* data, std::size_t charCount) {
    if (data == nullptr || charCount == 0) {
        return {};
    }
    const int intLen = static_cast<int>(charCount);
    const int required = ::WideCharToMultiByte(CP_UTF8, 0, data, intLen, nullptr, 0, nullptr, nullptr);
    if (required <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(required), '\0');
    const int written = ::WideCharToMultiByte(CP_UTF8, 0, data, intLen, out.data(), required, nullptr, nullptr);
    if (written <= 0) {
        return {};
    }
    return out;
}

std::string ansiToUtf8(const char* data, std::size_t byteCount) {
    if (data == nullptr || byteCount == 0) {
        return {};
    }
    const int intLen = static_cast<int>(byteCount);
    const int wideLen = ::MultiByteToWideChar(CP_ACP, 0, data, intLen, nullptr, 0);
    if (wideLen <= 0) {
        return {};
    }
    std::wstring wide(static_cast<std::size_t>(wideLen), L'\0');
    if (::MultiByteToWideChar(CP_ACP, 0, data, intLen, wide.data(), wideLen) <= 0) {
        return {};
    }
    return wideToUtf8(wide.data(), wide.size());
}

std::size_t boundedWcsLen(const wchar_t* data, std::size_t maxChars) noexcept {
    std::size_t len = 0;
    while (len < maxChars && data[len] != L'\0') {
        ++len;
    }
    return len;
}

std::size_t boundedStrLen(const char* data, std::size_t maxBytes) noexcept {
    std::size_t len = 0;
    while (len < maxBytes && data[len] != '\0') {
        ++len;
    }
    return len;
}

bool isSafeMemoryFormat(UINT fmt) noexcept {
    // Skip GDI / kernel handle formats that are NOT HGLOBAL memory blocks.
    switch (fmt) {
        case CF_BITMAP:
        case CF_METAFILEPICT:
        case CF_ENHMETAFILE:
        case CF_PALETTE:
        case CF_OWNERDISPLAY:
        case CF_DSPBITMAP:
        case CF_DSPMETAFILEPICT:
        case CF_DSPENHMETAFILE:
            return false;
        default:
            break;
    }
    if (fmt >= CF_GDIOBJFIRST && fmt <= CF_GDIOBJLAST) {
        return false;
    }

    // Skip process-bound OLE/COM/Link formats that cannot survive cross-process restore
    // and would waste quarantine budget or cause Excel to fall back to plain text.
    if (fmt >= 0xC000) {
        wchar_t name[128] = {};
        const int len = ::GetClipboardFormatNameW(fmt, name, 128);
        if (len > 0) {
            const std::wstring_view n(name, static_cast<std::size_t>(len));
            if (n == L"Ole Private Data" || n == L"DataObject" ||
                n == L"Embed Source" || n == L"Object Descriptor" ||
                n == L"Link Source" || n == L"Link Source Descriptor" ||
                n == L"ObjectLink" || n == L"OwnerLink" || n == L"Link" ||
                n == L"Native") {
                return false;
            }
        }
    }
    return true;
}

} // namespace

ClipboardListener::ClipboardListener(std::size_t maxTextBytes)
    : maxTextBytes_(maxTextBytes) {}

ClipboardListener::~ClipboardListener() {
    stop();
}

bool ClipboardListener::start(UpdateCallback callback) {
    stop();
    callback_ = std::move(callback);
    lastError_ = ERROR_SUCCESS;

    HINSTANCE hInstance = ::GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = &ClipboardListener::windowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kListenerWindowClass;

    windowClassAtom_ = ::RegisterClassExW(&wc);
    if (windowClassAtom_ == 0 && ::GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        lastError_ = ::GetLastError();
        return false;
    }

    // Hidden top-level window as specified in Master Spec Section 4.1 A.
    HWND rawHwnd = ::CreateWindowExW(
        0,
        kListenerWindowClass,
        L"CSG Clipboard Listener",
        WS_OVERLAPPED,
        0, 0, 0, 0,
        nullptr,
        nullptr,
        hInstance,
        this);

    if (rawHwnd == nullptr) {
        lastError_ = ::GetLastError();
        return false;
    }

    hwnd_.reset(rawHwnd);

    if (::AddClipboardFormatListener(hwnd_.get()) == FALSE) {
        lastError_ = ::GetLastError();
        hwnd_.reset();
        return false;
    }

    listening_ = true;
    return true;
}

void ClipboardListener::stop() noexcept {
    if (hwnd_) {
        ::KillTimer(hwnd_.get(), kDebounceTimerId);
        if (listening_) {
            ::RemoveClipboardFormatListener(hwnd_.get());
        }
        hwnd_.reset();
    }
    listening_ = false;
    lastHandledSequence_ = 0;
    callback_ = nullptr;
}

std::uint32_t ClipboardListener::currentSequenceNumber() noexcept {
    return static_cast<std::uint32_t>(::GetClipboardSequenceNumber());
}

bool ClipboardListener::quarantineClipboard(
    HWND ownerHwnd,
    std::vector<SavedClipboardFormat>& outSavedFormats,
    std::uint32_t* outNewSequence) noexcept {
    outSavedFormats.clear();
    std::size_t totalBytes = 0;

    bool ok = false;
    {
        ClipboardOpenGuard guard(ownerHwnd);
        if (!guard) {
            return false;
        }

        const UINT cfHtml = ::RegisterClipboardFormatW(L"HTML Format");

        // Principle 1 & 2: Prioritize CF_UNICODETEXT and HTML Format first within the 64 MiB total RAM cap,
        // then snapshot remaining memory-backed formats (RTF, BIFF12, XML, etc.) for faithful restore.
        std::vector<UINT> orderedFormats;
        UINT fmt = 0;
        while ((fmt = ::EnumClipboardFormats(fmt)) != 0) {
            if (!isSafeMemoryFormat(fmt)) {
                continue;
            }
            if (fmt == CF_UNICODETEXT || (cfHtml != 0 && fmt == cfHtml)) {
                orderedFormats.insert(orderedFormats.begin(), fmt);
            } else {
                orderedFormats.push_back(fmt);
            }
        }

        for (UINT curFmt : orderedFormats) {
            HANDLE hData = ::GetClipboardData(curFmt);
            if (hData == nullptr) {
                continue;
            }
            const SIZE_T sz = ::GlobalSize(hData);
            if (sz == 0 || totalBytes + sz > kDefaultMaxQuarantineBytes) {
                continue;
            }
            GlobalLockGuard lock(static_cast<HGLOBAL>(hData));
            if (!lock) {
                continue;
            }
            SavedClipboardFormat saved{};
            saved.format = static_cast<std::uint32_t>(curFmt);
            saved.bytes.resize(sz);
            std::memcpy(saved.bytes.data(), lock.data(), sz);
            totalBytes += sz;
            outSavedFormats.push_back(std::move(saved));
        }

        ok = (::EmptyClipboard() != FALSE);
    }

    if (ok && outNewSequence != nullptr) {
        *outNewSequence = currentSequenceNumber();
    }
    return ok;
}

bool ClipboardListener::restoreAllFormats(
    HWND ownerHwnd,
    const std::vector<SavedClipboardFormat>& savedFormats,
    std::uint32_t* outNewSequence) noexcept {
    if (savedFormats.empty()) {
        return false;
    }

    bool anyWritten = false;
    {
        ClipboardOpenGuard guard(ownerHwnd);
        if (!guard) {
            return false;
        }
        if (::EmptyClipboard() == FALSE) {
            return false;
        }

        for (const auto& saved : savedFormats) {
            if (saved.bytes.empty()) continue;
            HGLOBAL hMem = ::GlobalAlloc(GMEM_MOVEABLE, saved.bytes.size());
            if (hMem == nullptr) continue;
            {
                GlobalLockGuard lock(hMem);
                if (!lock) {
                    ::GlobalFree(hMem);
                    continue;
                }
                std::memcpy(const_cast<void*>(lock.data()), saved.bytes.data(), saved.bytes.size());
            }
            if (::SetClipboardData(static_cast<UINT>(saved.format), hMem) == nullptr) {
                ::GlobalFree(hMem);
            } else {
                anyWritten = true;
            }
        }
    }

    if (anyWritten && outNewSequence != nullptr) {
        *outNewSequence = currentSequenceNumber();
    }
    return anyWritten;
}

bool ClipboardListener::clearClipboard(HWND ownerHwnd, std::uint32_t* outNewSequence) noexcept {
    bool ok = false;
    {
        ClipboardOpenGuard guard(ownerHwnd);
        if (!guard) {
            return false;
        }
        ok = (::EmptyClipboard() != FALSE);
    }
    // Read sequence number AFTER CloseClipboard() so any OS-synthesized format bump is included.
    if (ok && outNewSequence != nullptr) {
        *outNewSequence = currentSequenceNumber();
    }
    return ok;
}

bool ClipboardListener::setClipboardUtf8Text(
    HWND ownerHwnd,
    std::string_view utf8Text,
    std::uint32_t* outNewSequence) noexcept {
    return setClipboardTextAndHtml(ownerHwnd, utf8Text, {}, outNewSequence);
}

bool ClipboardListener::setClipboardTextAndHtml(
    HWND ownerHwnd,
    std::string_view utf8Text,
    std::string_view cfHtmlRaw,
    std::uint32_t* outNewSequence) noexcept {
    if (utf8Text.empty()) {
        return clearClipboard(ownerHwnd, outNewSequence);
    }

    const int wideLen = ::MultiByteToWideChar(
        CP_UTF8, 0, utf8Text.data(), static_cast<int>(utf8Text.size()), nullptr, 0);
    if (wideLen <= 0) {
        return false;
    }

    HGLOBAL hMem = ::GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(wideLen + 1) * sizeof(wchar_t));
    if (hMem == nullptr) {
        return false;
    }

    {
        GlobalLockGuard lock(hMem);
        if (!lock) {
            ::GlobalFree(hMem);
            return false;
        }
        auto* dst = const_cast<wchar_t*>(static_cast<const wchar_t*>(lock.data()));
        ::MultiByteToWideChar(
            CP_UTF8, 0, utf8Text.data(), static_cast<int>(utf8Text.size()), dst, wideLen);
        dst[wideLen] = L'\0';
    }

    HGLOBAL hHtmlMem = nullptr;
    const UINT cfHtml = cfHtmlRaw.empty() ? 0u : ::RegisterClipboardFormatW(L"HTML Format");
    if (cfHtml != 0 && !cfHtmlRaw.empty()) {
        hHtmlMem = ::GlobalAlloc(GMEM_MOVEABLE, cfHtmlRaw.size() + 1);
        if (hHtmlMem != nullptr) {
            GlobalLockGuard htmlLock(hHtmlMem);
            if (htmlLock) {
                auto* dst = const_cast<char*>(static_cast<const char*>(htmlLock.data()));
                std::memcpy(dst, cfHtmlRaw.data(), cfHtmlRaw.size());
                dst[cfHtmlRaw.size()] = '\0';
            } else {
                ::GlobalFree(hHtmlMem);
                hHtmlMem = nullptr;
            }
        }
    }

    {
        ClipboardOpenGuard guard(ownerHwnd);
        if (!guard) {
            ::GlobalFree(hMem);
            if (hHtmlMem) ::GlobalFree(hHtmlMem);
            return false;
        }
        if (::EmptyClipboard() == FALSE) {
            ::GlobalFree(hMem);
            if (hHtmlMem) ::GlobalFree(hHtmlMem);
            return false;
        }
        if (::SetClipboardData(CF_UNICODETEXT, hMem) == nullptr) {
            ::GlobalFree(hMem);
            if (hHtmlMem) ::GlobalFree(hHtmlMem);
            return false;
        }
        if (hHtmlMem != nullptr) {
            if (::SetClipboardData(cfHtml, hHtmlMem) == nullptr) {
                ::GlobalFree(hHtmlMem);
            }
        }
    }

    // Read sequence number AFTER CloseClipboard() so synthesized CF_TEXT/CF_OEMTEXT bumps are included.
    if (outNewSequence != nullptr) {
        *outNewSequence = currentSequenceNumber();
    }
    return true;
}

ClipboardCapture ClipboardListener::readCurrentClipboard(HWND ownerHwnd, std::size_t maxTextBytes) {
    ClipboardCapture capture{};
    capture.sequenceNumber = currentSequenceNumber();
    capture.capturedAtUtc = std::chrono::system_clock::now();

    ClipboardOpenGuard clipGuard(ownerHwnd);
    if (!clipGuard) {
        capture.status = ClipboardReadStatus::OpenFailed;
        return capture;
    }

    const UINT cfHtml = ::RegisterClipboardFormatW(L"HTML Format");
    const UINT cfRtf = ::RegisterClipboardFormatW(L"Rich Text Format");

    UINT fmt = 0;
    bool anyFormat = false;
    while ((fmt = ::EnumClipboardFormats(fmt)) != 0) {
        anyFormat = true;
        if (fmt == CF_UNICODETEXT) {
            capture.formats.hasUnicodeText = true;
        } else if (fmt == CF_TEXT) {
            capture.formats.hasAnsiText = true;
        } else if (fmt == CF_HDROP) {
            capture.formats.hasFileDrop = true;
        } else if (fmt == CF_BITMAP || fmt == CF_DIB || fmt == CF_DIBV5) {
            capture.formats.hasImage = true;
        } else if (cfHtml != 0 && fmt == cfHtml) {
            capture.formats.hasHtml = true;
        } else if (cfRtf != 0 && fmt == cfRtf) {
            capture.formats.hasRtf = true;
        } else {
            capture.formats.hasOtherFormats = true;
        }
    }

    if (!anyFormat) {
        capture.status = ClipboardReadStatus::Empty;
        return capture;
    }

    if (capture.formats.hasUnicodeText) {
        HGLOBAL hData = ::GetClipboardData(CF_UNICODETEXT);
        if (hData == nullptr) {
            capture.status = ClipboardReadStatus::DecodeFailed;
            return capture;
        }

        const SIZE_T rawBytes = ::GlobalSize(hData);
        // UTF-16 can take up to 2 bytes per ASCII char; allow 2x maxTextBytes raw buffer before UTF-8 check.
        if (rawBytes > maxTextBytes * 2 + sizeof(wchar_t)) {
            capture.textByteSize = rawBytes;
            capture.status = ClipboardReadStatus::TooLarge;
            return capture;
        }

        GlobalLockGuard lock(hData);
        if (!lock) {
            capture.status = ClipboardReadStatus::DecodeFailed;
            return capture;
        }

        const auto* widePtr = static_cast<const wchar_t*>(lock.data());
        const std::size_t maxChars = rawBytes / sizeof(wchar_t);
        const std::size_t charLen = boundedWcsLen(widePtr, maxChars);

        if (charLen == 0) {
            capture.status = ClipboardReadStatus::Empty;
            return capture;
        }

        std::string utf8 = wideToUtf8(widePtr, charLen);
        if (utf8.empty()) {
            capture.status = ClipboardReadStatus::DecodeFailed;
            return capture;
        }
        if (utf8.size() > maxTextBytes) {
            capture.textByteSize = utf8.size();
            capture.status = ClipboardReadStatus::TooLarge;
            return capture;
        }

        capture.textByteSize = utf8.size();
        capture.utf8Text = std::move(utf8);
        capture.status = ClipboardReadStatus::Ok;
        // Principle 1: Do NOT read HTML or binary formats during normal capture;
        // they are only snapshotted if sensitive content is actually detected.
        return capture;
    }

    if (capture.formats.hasAnsiText) {
        HGLOBAL hData = ::GetClipboardData(CF_TEXT);
        if (hData == nullptr) {
            capture.status = ClipboardReadStatus::DecodeFailed;
            return capture;
        }

        const SIZE_T rawBytes = ::GlobalSize(hData);
        if (rawBytes > maxTextBytes + 1) {
            capture.textByteSize = rawBytes;
            capture.status = ClipboardReadStatus::TooLarge;
            return capture;
        }

        GlobalLockGuard lock(hData);
        if (!lock) {
            capture.status = ClipboardReadStatus::DecodeFailed;
            return capture;
        }

        const auto* ansiPtr = static_cast<const char*>(lock.data());
        const std::size_t byteLen = boundedStrLen(ansiPtr, rawBytes);
        if (byteLen == 0) {
            capture.status = ClipboardReadStatus::Empty;
            return capture;
        }

        std::string utf8 = ansiToUtf8(ansiPtr, byteLen);
        if (utf8.empty()) {
            capture.status = ClipboardReadStatus::DecodeFailed;
            return capture;
        }
        if (utf8.size() > maxTextBytes) {
            capture.textByteSize = utf8.size();
            capture.status = ClipboardReadStatus::TooLarge;
            return capture;
        }

        capture.textByteSize = utf8.size();
        capture.utf8Text = std::move(utf8);
        capture.status = ClipboardReadStatus::Ok;
        // Principle 1: Do NOT read HTML or binary formats during normal capture;
        // they are only snapshotted if sensitive content is actually detected.
        return capture;
    }

    capture.status = ClipboardReadStatus::UnsupportedFormatOnly;
    return capture;
}

LRESULT CALLBACK ClipboardListener::windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<ClipboardListener*>(createStruct->lpCreateParams);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return ::DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    auto* self = reinterpret_cast<ClipboardListener*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self != nullptr) {
        return self->handleMessage(msg, wParam, lParam);
    }
    return ::DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT ClipboardListener::handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CLIPBOARDUPDATE:
            // Debounce rapid bursts of clipboard notifications.
            ::SetTimer(hwnd_.get(), kDebounceTimerId, kDebounceMs, nullptr);
            return 0;

        case WM_TIMER:
            if (wParam == kDebounceTimerId) {
                ::KillTimer(hwnd_.get(), kDebounceTimerId);
                dispatchClipboardUpdate();
                return 0;
            }
            break;

        default:
            break;
    }
    return ::DefWindowProcW(hwnd_.get(), msg, wParam, lParam);
}

void ClipboardListener::dispatchClipboardUpdate() {
    const std::uint32_t seq = currentSequenceNumber();
    if (seq != 0 && seq == lastHandledSequence_) {
        return;
    }
    lastHandledSequence_ = seq;

    if (callback_) {
        ClipboardCapture capture = readCurrentClipboard(hwnd_.get(), maxTextBytes_);
        callback_(std::move(capture));
    }
}

} // namespace csg::platform::win
