#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>

namespace csg::constants {

inline constexpr const char* kAppName = "ClipboardSecurityGuard";
inline constexpr const wchar_t* kAppNameW = L"ClipboardSecurityGuard";
inline constexpr const char* kAppVersion = "0.1.0";

inline constexpr std::size_t kDefaultMaxTextBytes = 1024 * 1024; // 1 MiB
inline constexpr int kDefaultSafeMaxScore = 29;
inline constexpr int kDefaultWarningMaxScore = 69;
inline constexpr int kMaxRiskScore = 100;

inline constexpr std::chrono::milliseconds kDefaultApprovalTtl{30000};
inline constexpr int kDefaultRetentionDays = 30;
inline constexpr int kDatabaseSchemaVersion = 1;

} // namespace csg::constants
