#pragma once

#include "common/Types.h"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace csg::policy {

struct TrustedAppEntry {
    std::int64_t id = 0;
    std::string displayName;
    std::wstring executablePath;
    std::wstring normalizedPath;
    bool enabled = true;
    std::string note;
    std::string createdAtUtc;
    std::string updatedAtUtc;
};

class TrustedAppStore {
public:
    TrustedAppStore() = default;

    void setEntries(std::vector<TrustedAppEntry> entries);
    [[nodiscard]] std::vector<TrustedAppEntry> entries() const;

    // Adds or updates by normalized executable path. Returns normalized path.
    std::wstring upsert(TrustedAppEntry entry);
    bool removeByNormalizedPath(std::wstring_view normalizedPath);
    bool setEnabled(std::wstring_view normalizedPath, bool enabled);

    // Matches strictly by normalized executable identity, NEVER by window title or display name.
    [[nodiscard]] bool isTrusted(const ProcessIdentity& process) const;
    [[nodiscard]] bool isTrustedPath(std::wstring_view executablePath) const;

    // Security check (Section 13.3): warn if path is in a writable temporary directory.
    [[nodiscard]] static bool isWritableTempPath(std::wstring_view normalizedPath);

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::wstring, TrustedAppEntry> entriesByPath_;
};

} // namespace csg::policy
