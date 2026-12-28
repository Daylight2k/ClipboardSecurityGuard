#include "platform/windows/ForegroundProcessResolver.h"

#include "platform/windows/Win32Handles.h"

#include <algorithm>
#include <cwctype>
#include <vector>

namespace csg::platform::win {

ProcessIdentity ForegroundProcessResolver::resolveForeground() noexcept {
    HWND hwnd = ::GetForegroundWindow();
    return resolveWindow(hwnd);
}

ProcessIdentity ForegroundProcessResolver::resolveWindow(HWND hwnd) noexcept {
    ProcessIdentity id{};
    id.windowHandle = reinterpret_cast<std::uintptr_t>(hwnd);
    if (hwnd == nullptr) {
        return id;
    }

    DWORD pid = 0;
    ::GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) {
        id.win32Error = ::GetLastError();
        return id;
    }

    return resolveProcessId(static_cast<std::uint32_t>(pid), hwnd);
}

ProcessIdentity ForegroundProcessResolver::resolveProcessId(std::uint32_t pid, HWND hwnd) noexcept {
    ProcessIdentity id{};
    id.processId = pid;
    id.windowHandle = reinterpret_cast<std::uintptr_t>(hwnd);

    if (pid == 0) {
        return id;
    }

    UniqueHandle process(::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    if (!process) {
        id.win32Error = ::GetLastError();
        id.accessDenied = (id.win32Error == ERROR_ACCESS_DENIED);
        return id;
    }

    try {
        std::vector<wchar_t> buffer(512, L'\0');
        for (int attempt = 0; attempt < 4; ++attempt) {
            DWORD size = static_cast<DWORD>(buffer.size());
            if (::QueryFullProcessImageNameW(process.get(), 0, buffer.data(), &size) != FALSE) {
                id.executablePath.assign(buffer.data(), size);
                id.normalizedPath = normalizeExecutablePath(id.executablePath);
                id.executableName = extractExecutableName(id.executablePath);
                id.resolved = !id.normalizedPath.empty();
                return id;
            }

            DWORD err = ::GetLastError();
            if (err == ERROR_INSUFFICIENT_BUFFER && buffer.size() < 32768) {
                buffer.resize(buffer.size() * 2, L'\0');
                continue;
            }

            id.win32Error = err;
            id.accessDenied = (err == ERROR_ACCESS_DENIED);
            return id;
        }
    } catch (...) {
        id.resolved = false;
    }

    return id;
}

std::wstring ForegroundProcessResolver::normalizeExecutablePath(std::wstring_view rawPath) {
    if (rawPath.empty()) {
        return {};
    }

    std::wstring path(rawPath);

    // Strip Win32 extended-length prefix if present.
    if (path.rfind(L"\\\\?\\", 0) == 0) {
        path.erase(0, 4);
    }

    // Normalize slashes to backslashes.
    std::replace(path.begin(), path.end(), L'/', L'\\');

    // Collapse duplicate internal backslashes while preserving UNC prefix if any.
    std::wstring collapsed;
    collapsed.reserve(path.size());
    bool isUnc = path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\';
    std::size_t startIdx = isUnc ? 2 : 0;
    if (isUnc) {
        collapsed.append(L"\\\\");
    }
    bool prevSlash = false;
    for (std::size_t i = startIdx; i < path.size(); ++i) {
        wchar_t ch = path[i];
        if (ch == L'\\') {
            if (!prevSlash) {
                collapsed.push_back(ch);
            }
            prevSlash = true;
        } else {
            collapsed.push_back(static_cast<wchar_t>(std::towlower(ch)));
            prevSlash = false;
        }
    }

    return collapsed;
}

std::wstring ForegroundProcessResolver::extractExecutableName(std::wstring_view path) {
    if (path.empty()) {
        return {};
    }
    const std::size_t pos = path.find_last_of(L"\\/");
    if (pos == std::wstring_view::npos) {
        return std::wstring(path);
    }
    return std::wstring(path.substr(pos + 1));
}

} // namespace csg::platform::win
