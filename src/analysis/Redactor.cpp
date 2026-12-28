#include "analysis/Redactor.h"

#include <algorithm>
#include <cctype>

namespace csg::analysis {

namespace {
constexpr std::string_view kMask = "••••••••";
} // namespace

std::string Redactor::redactToken(std::string_view token, std::size_t keepPrefix, std::size_t keepSuffix) {
    if (token.empty()) {
        return std::string(kMask);
    }
    if (token.size() <= keepPrefix + keepSuffix + 2) {
        return std::string(kMask);
    }
    std::string out;
    out.reserve(keepPrefix + kMask.size() + keepSuffix);
    out.append(token.substr(0, keepPrefix));
    out.append(kMask);
    out.append(token.substr(token.size() - keepSuffix));
    return out;
}

std::string Redactor::redactAssignment(std::string_view key, std::string_view separator) {
    std::string out;
    out.reserve(key.size() + separator.size() + kMask.size());
    out.append(key);
    out.append(separator);
    out.append(kMask);
    return out;
}

std::string Redactor::redactDatabaseUri(std::string_view uri) {
    const std::size_t schemeEnd = uri.find("://");
    if (schemeEnd == std::string_view::npos) {
        return "[DB CONNECTION STRING REDACTED]";
    }
    const std::size_t atPos = uri.find('@', schemeEnd + 3);
    if (atPos == std::string_view::npos) {
        return std::string(uri.substr(0, schemeEnd + 3)) + "[REDACTED]";
    }

    std::string out;
    out.append(uri.substr(0, schemeEnd + 3));
    out.append("[REDACTED]");
    // Keep only host/path portion (truncated to 48 chars so query params with secrets cannot leak).
    std::string_view rest = uri.substr(atPos);
    const std::size_t queryPos = rest.find('?');
    if (queryPos != std::string_view::npos) {
        rest = rest.substr(0, queryPos);
    }
    if (rest.size() > 48) {
        rest = rest.substr(0, 48);
    }
    out.append(rest);
    return out;
}

std::string Redactor::redactEmail(std::string_view email) {
    const std::size_t atPos = email.find('@');
    if (atPos == std::string_view::npos || atPos == 0) {
        return std::string(kMask);
    }
    const std::size_t visible = std::min<std::size_t>(2, atPos);
    std::string out;
    out.append(email.substr(0, visible));
    out.append(kMask);
    out.append(email.substr(atPos));
    return out;
}

std::string Redactor::redactPhone(std::string_view phone) {
    std::string digits;
    for (char c : phone) {
        if (std::isdigit(static_cast<unsigned char>(c))) {
            digits.push_back(c);
        }
    }
    if (digits.size() <= 4) {
        return std::string(kMask);
    }
    return std::string(kMask) + digits.substr(digits.size() - 4);
}

std::string Redactor::redactPrivateKey() {
    return "[PRIVATE KEY CONTENT REDACTED]";
}

} // namespace csg::analysis
