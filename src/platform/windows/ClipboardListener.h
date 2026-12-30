#pragma once

#include "common/Types.h"
#include "platform/windows/Win32Handles.h"

#include <Windows.h>

#include <cstddef>
#include <cstdint>
#include <functional>

namespace csg::platform::win {

class ClipboardListener {
public:
    using UpdateCallback = std::function<void(ClipboardCapture&&)>;

    explicit ClipboardListener(std::size_t maxTextBytes = kDefaultMaxClipboardBytes);
    ~ClipboardListener();

    ClipboardListener(const ClipboardListener&) = delete;
    ClipboardListener& operator=(const ClipboardListener&) = delete;

    // Must be called on a thread that runs a Win32 message loop.
    [[nodiscard]] bool start(UpdateCallback callback);
    void stop() noexcept;

    [[nodiscard]] bool isRunning() const noexcept { return listening_; }
    [[nodiscard]] HWND hwnd() const noexcept { return hwnd_.get(); }
    [[nodiscard]] DWORD lastError() const noexcept { return lastError_; }

    // Safe bounded read of current clipboard without modifying clipboard contents.
    [[nodiscard]] static ClipboardCapture readCurrentClipboard(
        HWND ownerHwnd,
        std::size_t maxTextBytes = kDefaultMaxClipboardBytes);

    [[nodiscard]] static std::uint32_t currentSequenceNumber() noexcept;

    // Atomically snapshots all memory-backed clipboard formats (Excel, Word, HTML, Unicode text...)
    // and empties the clipboard in a single OpenClipboard lock so nothing can be pasted until confirmed.
    [[nodiscard]] static bool quarantineClipboard(
        HWND ownerHwnd,
        std::vector<SavedClipboardFormat>& outSavedFormats,
        std::uint32_t* outNewSequence = nullptr) noexcept;

    // Restores all previously quarantined clipboard formats verbatim (preserving Excel colors/formulas).
    [[nodiscard]] static bool restoreAllFormats(
        HWND ownerHwnd,
        const std::vector<SavedClipboardFormat>& savedFormats,
        std::uint32_t* outNewSequence = nullptr) noexcept;

    // Used exclusively in CopyGuard mode to quarantine/restore flagged text.
    [[nodiscard]] static bool clearClipboard(HWND ownerHwnd, std::uint32_t* outNewSequence = nullptr) noexcept;
    [[nodiscard]] static bool setClipboardUtf8Text(
        HWND ownerHwnd,
        std::string_view utf8Text,
        std::uint32_t* outNewSequence = nullptr) noexcept;
    [[nodiscard]] static bool setClipboardTextAndHtml(
        HWND ownerHwnd,
        std::string_view utf8Text,
        std::string_view cfHtmlRaw,
        std::uint32_t* outNewSequence = nullptr) noexcept;

private:
    static constexpr UINT_PTR kDebounceTimerId = 1;
    static constexpr UINT kDebounceMs = 30;

    static LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    void dispatchClipboardUpdate();

    std::size_t maxTextBytes_ = kDefaultMaxClipboardBytes;
    UpdateCallback callback_;
    UniqueHwnd hwnd_;
    ATOM windowClassAtom_ = 0;
    bool listening_ = false;
    std::uint32_t lastHandledSequence_ = 0;
    DWORD lastError_ = ERROR_SUCCESS;
};

} // namespace csg::platform::win
