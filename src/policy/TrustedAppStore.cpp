#include "policy/TrustedAppStore.h"

#include "platform/windows/ForegroundProcessResolver.h"

#include <algorithm>

namespace csg::policy {

void TrustedAppStore::setEntries(std::vector<TrustedAppEntry> entries) {
    std::lock_guard lock(mutex_);
    entriesByPath_.clear();
    for (auto& entry : entries) {
        if (entry.normalizedPath.empty()) {
            entry.normalizedPath = platform::win::ForegroundProcessResolver::normalizeExecutablePath(entry.executablePath);
        }
        if (!entry.normalizedPath.empty()) {
            entriesByPath_[entry.normalizedPath] = std::move(entry);
        }
    }
}

std::vector<TrustedAppEntry> TrustedAppStore::entries() const {
    std::lock_guard lock(mutex_);
    std::vector<TrustedAppEntry> out;
    out.reserve(entriesByPath_.size());
    for (const auto& [_, entry] : entriesByPath_) {
        out.push_back(entry);
    }
    std::sort(out.begin(), out.end(), [](const TrustedAppEntry& a, const TrustedAppEntry& b) {
        return a.normalizedPath < b.normalizedPath;
    });
    return out;
}

std::wstring TrustedAppStore::upsert(TrustedAppEntry entry) {
    const std::wstring key = platform::win::ForegroundProcessResolver::normalizeExecutablePath(entry.executablePath);
    if (key.empty()) {
        return {};
    }
    entry.normalizedPath = key;
    std::lock_guard lock(mutex_);
    entriesByPath_[key] = std::move(entry);
    return key;
}

bool TrustedAppStore::removeByNormalizedPath(std::wstring_view normalizedPath) {
    const std::wstring key = platform::win::ForegroundProcessResolver::normalizeExecutablePath(normalizedPath);
    std::lock_guard lock(mutex_);
    return entriesByPath_.erase(key) > 0;
}

bool TrustedAppStore::setEnabled(std::wstring_view normalizedPath, bool enabled) {
    const std::wstring key = platform::win::ForegroundProcessResolver::normalizeExecutablePath(normalizedPath);
    std::lock_guard lock(mutex_);
    const auto it = entriesByPath_.find(key);
    if (it == entriesByPath_.end()) {
        return false;
    }
    it->second.enabled = enabled;
    return true;
}

bool TrustedAppStore::isTrusted(const ProcessIdentity& process) const {
    if (process.isUnknown()) {
        return false;
    }
    std::lock_guard lock(mutex_);
    const auto it = entriesByPath_.find(process.normalizedPath);
    return it != entriesByPath_.end() && it->second.enabled;
}

bool TrustedAppStore::isTrustedPath(std::wstring_view executablePath) const {
    const std::wstring norm = platform::win::ForegroundProcessResolver::normalizeExecutablePath(executablePath);
    if (norm.empty()) {
        return false;
    }
    std::lock_guard lock(mutex_);
    const auto it = entriesByPath_.find(norm);
    return it != entriesByPath_.end() && it->second.enabled;
}

bool TrustedAppStore::isWritableTempPath(std::wstring_view normalizedPath) {
    return normalizedPath.find(L"\\appdata\\local\\temp\\") != std::wstring_view::npos ||
           normalizedPath.find(L"\\windows\\temp\\") != std::wstring_view::npos ||
           normalizedPath.find(L"\\temp\\") != std::wstring_view::npos ||
           normalizedPath.find(L"\\tmp\\") != std::wstring_view::npos;
}

} // namespace csg::policy
