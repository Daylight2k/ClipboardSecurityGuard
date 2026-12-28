#pragma once

#include "common/Types.h"

#include <Windows.h>

#include <string>
#include <string_view>

namespace csg::platform::win {

class ForegroundProcessResolver {
public:
    [[nodiscard]] static ProcessIdentity resolveForeground() noexcept;
    [[nodiscard]] static ProcessIdentity resolveWindow(HWND hwnd) noexcept;
    [[nodiscard]] static ProcessIdentity resolveProcessId(std::uint32_t pid, HWND hwnd = nullptr) noexcept;

    [[nodiscard]] static std::wstring normalizeExecutablePath(std::wstring_view rawPath);
    [[nodiscard]] static std::wstring extractExecutableName(std::wstring_view path);
};

} // namespace csg::platform::win
