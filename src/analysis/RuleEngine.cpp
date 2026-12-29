#include "analysis/RuleEngine.h"

#include "analysis/Redactor.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <regex>
#include <sstream>
#include <string>

namespace csg::analysis {

namespace {

bool isAsciiLower(char c) noexcept { return c >= 'a' && c <= 'z'; }
bool isAsciiUpper(char c) noexcept { return c >= 'A' && c <= 'Z'; }
bool isAsciiDigit(char c) noexcept { return c >= '0' && c <= '9'; }
bool isTokenChar(char c) noexcept {
    return isAsciiLower(c) || isAsciiUpper(c) || isAsciiDigit(c) ||
           c == '_' || c == '-' || c == '.' || c == '+' || c == '/' || c == '=';
}

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv.size(), '\0');
    std::transform(sv.begin(), sv.end(), out.begin(), [](unsigned char c) {
        return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : static_cast<char>(c);
    });
    return out;
}

std::string toUpperAscii(std::string_view sv) {
    std::string out(sv.size(), '\0');
    std::transform(sv.begin(), sv.end(), out.begin(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : static_cast<char>(c);
    });
    return out;
}

bool isLikelyPlaceholder(std::string_view value) {
    if (value.empty()) {
        return true;
    }
    const std::string lower = toLowerAscii(value);
    static constexpr std::array<std::string_view, 18> kPlaceholders = {
        "example", "changeme", "change_me", "your_password", "your-password",
        "your_api_key", "your-api-key", "placeholder", "redacted", "dummy",
        "sample", "test_password", "test1234", "password123", "xxxx", "****",
        "••••", "<password>"
    };
    for (const auto& p : kPlaceholders) {
        if (lower.find(p) != std::string::npos) {
            return true;
        }
    }

    // All same repeated char (e.g. "aaaaaaaaaa" or "0000000000")
    if (value.size() >= 4) {
        const char first = value.front();
        if (std::all_of(value.begin(), value.end(), [first](char c) { return c == first; })) {
            return true;
        }
    }
    return false;
}

double shannonEntropy(std::string_view s) {
    if (s.empty()) {
        return 0.0;
    }
    std::array<std::size_t, 256> counts{};
    for (unsigned char c : s) {
        ++counts[c];
    }
    double entropy = 0.0;
    const double len = static_cast<double>(s.size());
    for (std::size_t count : counts) {
        if (count > 0) {
            const double p = static_cast<double>(count) / len;
            entropy -= p * std::log2(p);
        }
    }
    return entropy;
}

bool parseIpv4(std::string_view ip, std::uint32_t& outAddr) noexcept {
    std::uint32_t octets[4] = {0, 0, 0, 0};
    int part = 0;
    std::uint32_t val = 0;
    int digits = 0;
    for (std::size_t i = 0; i <= ip.size(); ++i) {
        if (i == ip.size() || ip[i] == '.') {
            if (digits == 0 || digits > 3 || val > 255 || part >= 4) {
                return false;
            }
            octets[part++] = val;
            val = 0;
            digits = 0;
        } else if (isAsciiDigit(ip[i])) {
            val = val * 10 + static_cast<std::uint32_t>(ip[i] - '0');
            ++digits;
        } else {
            return false;
        }
    }
    if (part != 4) {
        return false;
    }
    outAddr = (octets[0] << 24) | (octets[1] << 16) | (octets[2] << 8) | octets[3];
    return true;
}

bool matchesIpRangePattern(std::string_view ip, std::uint32_t ipU32, std::string_view rawPattern) {
    // Trim whitespace
    while (!rawPattern.empty() && std::isspace(static_cast<unsigned char>(rawPattern.front()))) {
        rawPattern.remove_prefix(1);
    }
    while (!rawPattern.empty() && std::isspace(static_cast<unsigned char>(rawPattern.back()))) {
        rawPattern.remove_suffix(1);
    }
    if (rawPattern.empty()) {
        return false;
    }

    // 1. CIDR notation: a.b.c.d/prefixLen (0..32)
    const std::size_t slashPos = rawPattern.find('/');
    if (slashPos != std::string_view::npos) {
        const std::string_view baseStr = rawPattern.substr(0, slashPos);
        const std::string_view bitsStr = rawPattern.substr(slashPos + 1);
        std::uint32_t baseU32 = 0;
        if (!parseIpv4(baseStr, baseU32) || bitsStr.empty() || bitsStr.size() > 2) {
            return false;
        }
        int prefixLen = 0;
        for (char c : bitsStr) {
            if (!isAsciiDigit(c)) return false;
            prefixLen = prefixLen * 10 + (c - '0');
        }
        if (prefixLen < 0 || prefixLen > 32) {
            return false;
        }
        const std::uint32_t mask = (prefixLen == 0) ? 0u : (~0u << (32 - prefixLen));
        return (ipU32 & mask) == (baseU32 & mask);
    }

    // 2. Wildcard / prefix notation (e.g. "10.1", "10.1x", "10.1xx", "192.168.1.*", "172.16.")
    std::string_view cleaned = rawPattern;
    bool hadWildcard = false;
    while (!cleaned.empty() && (cleaned.back() == '*' || cleaned.back() == 'x' || cleaned.back() == 'X')) {
        cleaned.remove_suffix(1);
        hadWildcard = true;
    }
    if (cleaned.empty()) {
        return false;
    }

    // Exact IPv4 (3 dots, no wildcard, does not end with '.')
    const auto dotCount = std::count(cleaned.begin(), cleaned.end(), '.');
    if (!hadWildcard && dotCount == 3 && cleaned.back() != '.') {
        return ip == cleaned;
    }

    // Prefix match
    return ip.starts_with(cleaned);
}

struct ExtractedIp {
    std::string_view text;
    std::uint32_t value = 0;
};

std::string_view trimAscii(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return sv;
}

bool isIpLikePattern(std::string_view rawPattern) noexcept {
    const std::string_view pat = trimAscii(rawPattern);
    if (pat.empty() || !isAsciiDigit(pat.front())) {
        return false;
    }
    const std::size_t slashPos = pat.find('/');
    if (slashPos != std::string_view::npos) {
        std::uint32_t baseU32 = 0;
        const std::string_view bits = pat.substr(slashPos + 1);
        return parseIpv4(pat.substr(0, slashPos), baseU32) && !bits.empty() && bits.size() <= 2;
    }
    bool hasDot = false;
    for (char c : pat) {
        if (c == '.') {
            hasDot = true;
        } else if (!isAsciiDigit(c) && c != '*' && c != 'x' && c != 'X') {
            return false;
        }
    }
    return hasDot;
}

std::vector<ExtractedIp> extractIpv4Addresses(std::string_view text, const CancelToken* cancel) {
    std::vector<ExtractedIp> out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if ((i & 0xFFFF) == 0 && cancel != nullptr && cancel->isCancelled()) {
            return out;
        }
        if (!isAsciiDigit(text[i])) continue;
        if (i > 0 && (std::isalnum(static_cast<unsigned char>(text[i - 1])) || text[i - 1] == '.')) {
            continue;
        }
        std::size_t end = i;
        int dots = 0;
        while (end < text.size() && end - i < 16 && (isAsciiDigit(text[end]) || text[end] == '.')) {
            if (text[end] == '.') ++dots;
            ++end;
        }
        if (dots == 3) {
            const bool rightOk = (end == text.size()) ||
                                 (!std::isalnum(static_cast<unsigned char>(text[end])) && text[end] != '.');
            const std::string_view candidate = text.substr(i, end - i);
            std::uint32_t ipU32 = 0;
            if (rightOk && parseIpv4(candidate, ipU32)) {
                out.push_back(ExtractedIp{candidate, ipU32});
            }
        }
        i = end;
    }
    return out;
}

bool matchWildcardOnSameLine(std::string_view lowerText, std::string_view lowerPattern) {
    std::vector<std::string_view> parts;
    std::size_t pos = 0;
    while (pos <= lowerPattern.size()) {
        const std::size_t star = lowerPattern.find('*', pos);
        const std::string_view part = (star == std::string_view::npos)
            ? lowerPattern.substr(pos)
            : lowerPattern.substr(pos, star - pos);
        if (!part.empty()) {
            parts.push_back(part);
        }
        if (star == std::string_view::npos) break;
        pos = star + 1;
    }
    if (parts.empty()) {
        return false;
    }

    std::size_t search = 0;
    while (search < lowerText.size()) {
        const std::size_t firstPos = lowerText.find(parts[0], search);
        if (firstPos == std::string_view::npos) {
            return false;
        }
        if (parts.size() == 1) {
            return true;
        }
        std::size_t lineEnd = lowerText.find_first_of("\r\n", firstPos);
        if (lineEnd == std::string_view::npos) {
            lineEnd = lowerText.size();
        }
        const std::size_t maxEnd = std::min(lineEnd, firstPos + 256);
        std::size_t cur = firstPos + parts[0].size();
        bool allMatched = true;
        for (std::size_t i = 1; i < parts.size(); ++i) {
            const std::size_t nextPos = lowerText.find(parts[i], cur);
            if (nextPos == std::string_view::npos || nextPos + parts[i].size() > maxEnd) {
                allMatched = false;
                break;
            }
            cur = nextPos + parts[i].size();
        }
        if (allMatched) {
            return true;
        }
        search = firstPos + 1;
    }
    return false;
}

bool matchUnifiedPattern(
    std::string_view lowerText,
    const std::vector<ExtractedIp>& extractedIps,
    std::string_view rawPattern,
    std::string& matchedOut,
    bool& isIpMatch) {
    const std::string_view pat = trimAscii(rawPattern);
    if (pat.empty()) {
        return false;
    }
    isIpMatch = false;
    if (isIpLikePattern(pat)) {
        for (const auto& ip : extractedIps) {
            if (matchesIpRangePattern(ip.text, ip.value, pat)) {
                matchedOut = std::string(ip.text);
                isIpMatch = true;
                return true;
            }
        }
        return false;
    }

    const std::string lowPat = toLowerAscii(pat);
    if (lowPat.find('*') != std::string::npos) {
        if (matchWildcardOnSameLine(lowerText, lowPat)) {
            matchedOut = std::string(pat);
            return true;
        }
        return false;
    }

    if (lowerText.find(lowPat) != std::string::npos) {
        matchedOut = std::string(pat);
        return true;
    }
    return false;
}

bool isBase64UrlChar(char c) noexcept {
    return isAsciiLower(c) || isAsciiUpper(c) || isAsciiDigit(c) || c == '-' || c == '_';
}

bool isCancelled(const CancelToken* cancel) noexcept {
    return cancel != nullptr && cancel->isCancelled();
}

} // namespace

RuleEngine::RuleEngine(RuleEngineConfig config) : config_(std::move(config)) {}

void RuleEngine::setConfig(RuleEngineConfig config) {
    config_ = std::move(config);
}

const std::vector<RuleDescriptor>& RuleEngine::defaultCatalog() {
    static const std::vector<RuleDescriptor> kCatalog = {
        {"SECRET_PRIVATE_KEY", "PEM Private Key", "Detects PEM private key headers", FindingSeverity::Critical, 98, true},
        {"SSH_PRIVATE_KEY", "SSH Private Key", "Detects OpenSSH private key blocks", FindingSeverity::Critical, 98, true},
        {"DATABASE_CONNECTION_STRING", "Database Connection String", "Detects database URIs with embedded credentials", FindingSeverity::Critical, 95, true},
        {"SECRET_CLOUD_CREDENTIAL", "Cloud Credential", "Detects known cloud/SaaS token formats (AWS, GitHub, GitLab, Slack, Stripe)", FindingSeverity::Critical, 94, true},
        {"SECRET_BEARER_TOKEN", "Bearer Token", "Detects Authorization Bearer tokens", FindingSeverity::Critical, 90, true},
        {"SECRET_GENERIC_API_KEY", "Generic API Key", "Detects common API key prefixes and high-entropy key assignments", FindingSeverity::Critical, 84, true},
        {"SECRET_PASSWORD_ASSIGNMENT", "Password Assignment", "Detects context-aware password or secret assignments", FindingSeverity::Critical, 82, true},
        {"CUSTOM_CRITICAL_PATTERN", "Custom Critical Pattern / IP", "Detects user-configured critical keywords, wildcards, and internal IP ranges", FindingSeverity::Critical, 90, true},
        {"SECRET_JWT", "JSON Web Token (JWT)", "Detects three-part JWT-like tokens", FindingSeverity::Warning, 68, true},
        {"PERSONAL_DATA_EMAIL", "Email Address", "Detects email addresses", FindingSeverity::Warning, 32, true},
        {"PERSONAL_DATA_PHONE", "Phone Number", "Detects phone-like number patterns", FindingSeverity::Warning, 32, true},
        {"CUSTOM_WARNING_PATTERN", "Custom Warning Pattern / IP", "Detects user-configured warning keywords, domains, paths, wildcards, and IP ranges", FindingSeverity::Warning, 55, true}
    };
    return kCatalog;
}

std::vector<Finding> RuleEngine::analyze(std::string_view text, const CancelToken* cancel) const {
    std::vector<Finding> findings;
    if (text.empty() || isCancelled(cancel)) {
        return findings;
    }

    auto addFinding = [&](std::string ruleId,
                          std::string reasonCode,
                          std::string message,
                          std::string preview,
                          FindingSeverity defaultSev,
                          FindingConfidence confidence,
                          int score) {
        Finding f{};
        f.severity = config_.effectiveSeverity(ruleId, defaultSev);
        f.ruleId = std::move(ruleId);
        f.reasonCode = std::move(reasonCode);
        f.displayMessage = std::move(message);
        f.redactedPreview = std::move(preview);
        f.confidence = confidence;
        f.score = score;
        findings.push_back(std::move(f));
    };

    // 1. SSH_PRIVATE_KEY (fast substring scan)
    if (config_.isRuleEnabled("SSH_PRIVATE_KEY")) {
        if (text.find("-----BEGIN OPENSSH PRIVATE KEY-----") != std::string_view::npos) {
            addFinding(
                "SSH_PRIVATE_KEY",
                "ssh_private_key",
                "OpenSSH private key block detected",
                Redactor::redactPrivateKey(),
                FindingSeverity::Critical,
                FindingConfidence::High,
                98);
        }
    }
    if (isCancelled(cancel)) return findings;

    // 2. SECRET_PRIVATE_KEY (PEM private keys other than OpenSSH or generic PEM)
    if (config_.isRuleEnabled("SECRET_PRIVATE_KEY")) {
        const std::size_t pos = text.find("-----BEGIN ");
        if (pos != std::string_view::npos) {
            const std::size_t end = text.find("-----", pos + 11);
            if (end != std::string_view::npos && end - pos < 64) {
                const std::string_view header = text.substr(pos, end - pos + 5);
                if (header.find("PRIVATE KEY") != std::string_view::npos &&
                    header.find("OPENSSH PRIVATE KEY") == std::string_view::npos) {
                    addFinding(
                        "SECRET_PRIVATE_KEY",
                        "pem_private_key",
                        "PEM private key block detected",
                        Redactor::redactPrivateKey(),
                        FindingSeverity::Critical,
                        FindingConfidence::High,
                        98);
                }
            }
        }
    }
    if (isCancelled(cancel)) return findings;

    // 3. DATABASE_CONNECTION_STRING (fast scheme scan)
    if (config_.isRuleEnabled("DATABASE_CONNECTION_STRING")) {
        static constexpr std::array<std::string_view, 8> kSchemes = {
            "postgres://", "postgresql://", "mysql://", "mongodb://",
            "mongodb+srv://", "redis://", "rediss://", "amqp://"
        };
        const std::string lower = toLowerAscii(text);
        for (const auto& scheme : kSchemes) {
            const std::size_t p = lower.find(scheme);
            if (p != std::string::npos) {
                std::size_t end = p + scheme.size();
                while (end < text.size() && !std::isspace(static_cast<unsigned char>(text[end])) &&
                       text[end] != '"' && text[end] != '\'' && text[end] != ')') {
                    ++end;
                }
                const std::string_view uri = text.substr(p, end - p);
                const std::size_t atPos = uri.find('@', scheme.size());
                const std::size_t colonPos = uri.find(':', scheme.size());
                if (atPos != std::string_view::npos && colonPos != std::string_view::npos && colonPos < atPos) {
                    const std::string_view pass = uri.substr(colonPos + 1, atPos - colonPos - 1);
                    if (!isLikelyPlaceholder(pass)) {
                        addFinding(
                            "DATABASE_CONNECTION_STRING",
                            "database_uri_with_credentials",
                            "Database connection URI with embedded credentials detected",
                            Redactor::redactDatabaseUri(uri),
                            FindingSeverity::Critical,
                            FindingConfidence::High,
                            96);
                        break;
                    }
                }
            }
        }
    }
    if (isCancelled(cancel)) return findings;

    // 4. SECRET_CLOUD_CREDENTIAL (fast token scan)
    if (config_.isRuleEnabled("SECRET_CLOUD_CREDENTIAL")) {
        static constexpr std::array<std::pair<std::string_view, std::size_t>, 8> kCloudPrefixes = {{
            {"AKIA", 20},
            {"ASIA", 20},
            {"ghp_", 36},
            {"gho_", 36},
            {"github_pat_", 30},
            {"glpat-", 20},
            {"xoxb-", 24},
            {"sk_live_", 24}
        }};
        bool foundCloud = false;
        for (const auto& [prefix, minLen] : kCloudPrefixes) {
            std::size_t search = 0;
            while (!foundCloud) {
                const std::size_t p = text.find(prefix, search);
                if (p == std::string_view::npos) {
                    break;
                }
                const bool leftBoundary = (p == 0) || !isTokenChar(text[p - 1]);
                if (leftBoundary) {
                    std::size_t end = p + prefix.size();
                    while (end < text.size() && isTokenChar(text[end])) {
                        ++end;
                    }
                    const std::string_view tok = text.substr(p, end - p);
                    if (tok.size() >= minLen && !isLikelyPlaceholder(tok)) {
                        addFinding(
                            "SECRET_CLOUD_CREDENTIAL",
                            "cloud_credential",
                            "Possible cloud or service credential detected",
                            Redactor::redactToken(tok, std::min<std::size_t>(prefix.size(), 6), 3),
                            FindingSeverity::Critical,
                            FindingConfidence::High,
                            94);
                        foundCloud = true;
                        break;
                    }
                }
                search = p + prefix.size();
            }
            if (foundCloud) {
                break;
            }
        }
    }
    if (isCancelled(cancel)) return findings;

    // 5. SECRET_BEARER_TOKEN (case-insensitive linear scan for "bearer ")
    if (config_.isRuleEnabled("SECRET_BEARER_TOKEN")) {
        const std::string lower = toLowerAscii(text);
        std::size_t search = 0;
        while (true) {
            const std::size_t p = lower.find("bearer ", search);
            if (p == std::string::npos) {
                break;
            }
            const bool leftOk = (p == 0) || !std::isalnum(static_cast<unsigned char>(text[p - 1]));
            std::size_t tokStart = p + 7;
            while (tokStart < text.size() && text[tokStart] == ' ') {
                ++tokStart;
            }
            std::size_t tokEnd = tokStart;
            while (tokEnd < text.size() && isTokenChar(text[tokEnd])) {
                ++tokEnd;
            }
            const std::string_view tok = text.substr(tokStart, tokEnd - tokStart);
            if (leftOk && tok.size() >= 16 && !isLikelyPlaceholder(tok)) {
                addFinding(
                    "SECRET_BEARER_TOKEN",
                    "bearer_token",
                    "Possible Bearer authorization token detected",
                    "Bearer " + Redactor::redactToken(tok, 4, 3),
                    FindingSeverity::Critical,
                    FindingConfidence::High,
                    90);
                break;
            }
            search = p + 7;
        }
    }
    if (isCancelled(cancel)) return findings;

    // 6. SECRET_JWT (scan for "eyJ" three-part base64url token)
    if (config_.isRuleEnabled("SECRET_JWT")) {
        std::size_t search = 0;
        while (true) {
            const std::size_t p = text.find("eyJ", search);
            if (p == std::string_view::npos) {
                break;
            }
            const bool leftOk = (p == 0) || !isBase64UrlChar(text[p - 1]);
            if (leftOk) {
                const std::size_t dot1 = text.find('.', p);
                if (dot1 != std::string_view::npos && dot1 - p >= 12 && dot1 - p <= 512) {
                    const std::size_t dot2 = text.find('.', dot1 + 1);
                    if (dot2 != std::string_view::npos && dot2 - dot1 - 1 >= 12 && dot2 - dot1 - 1 <= 2048) {
                        std::size_t sigEnd = dot2 + 1;
                        while (sigEnd < text.size() && isBase64UrlChar(text[sigEnd])) {
                            ++sigEnd;
                        }
                        const std::size_t sigLen = sigEnd - (dot2 + 1);
                        if (sigLen >= 16) {
                            const std::string_view hdr = text.substr(p, dot1 - p);
                            const std::string_view payload = text.substr(dot1 + 1, dot2 - dot1 - 1);
                            const bool validChars =
                                std::all_of(hdr.begin(), hdr.end(), isBase64UrlChar) &&
                                std::all_of(payload.begin(), payload.end(), isBase64UrlChar);
                            if (validChars) {
                                const std::string_view jwt = text.substr(p, sigEnd - p);
                                addFinding(
                                    "SECRET_JWT",
                                    "jwt_token",
                                    "Possible JWT token detected",
                                    Redactor::redactToken(jwt, 6, 4),
                                    FindingSeverity::Warning,
                                    FindingConfidence::High,
                                    68);
                                break;
                            }
                        }
                    }
                }
            }
            search = p + 3;
        }
    }
    if (isCancelled(cancel)) return findings;

    // 7 & 8. Line-by-line scan for SECRET_GENERIC_API_KEY and SECRET_PASSWORD_ASSIGNMENT
    // Bounded line scanning guarantees linear O(N) performance even on 1 MiB clipboard payloads.
    const bool checkApiKey = config_.isRuleEnabled("SECRET_GENERIC_API_KEY");
    const bool checkPassword = config_.isRuleEnabled("SECRET_PASSWORD_ASSIGNMENT");
    if (checkApiKey || checkPassword) {
        bool foundApiKey = false;
        bool foundPassword = false;

        // First check prefixed sk- tokens (e.g., OpenAI/API keys) quickly.
        if (checkApiKey) {
            std::size_t search = 0;
            while (!foundApiKey) {
                const std::size_t p = text.find("sk-", search);
                if (p == std::string_view::npos) {
                    break;
                }
                const bool leftOk = (p == 0) || !isTokenChar(text[p - 1]);
                std::size_t end = p + 3;
                while (end < text.size() && isTokenChar(text[end])) {
                    ++end;
                }
                const std::string_view tok = text.substr(p, end - p);
                if (leftOk && tok.size() >= 20 && !isLikelyPlaceholder(tok) && shannonEntropy(tok) >= 3.2) {
                    addFinding(
                        "SECRET_GENERIC_API_KEY",
                        "generic_api_key",
                        "Possible API key detected",
                        Redactor::redactToken(tok, 3, 3),
                        FindingSeverity::Critical,
                        FindingConfidence::High,
                        88);
                    foundApiKey = true;
                    break;
                }
                search = p + 3;
            }
        }

        // Scan lines for key=value or key: value assignments.
        std::size_t lineStart = 0;
        std::size_t linesChecked = 0;
        while (lineStart < text.size() && (!foundApiKey || !foundPassword)) {
            if ((++linesChecked & 0x3FF) == 0 && isCancelled(cancel)) {
                return findings;
            }
            std::size_t lineEnd = text.find('\n', lineStart);
            if (lineEnd == std::string_view::npos) {
                lineEnd = text.size();
            }
            std::string_view line = text.substr(lineStart, lineEnd - lineStart);
            lineStart = (lineEnd < text.size()) ? lineEnd + 1 : text.size();

            if (line.size() < 8 || line.size() > 2048) {
                continue;
            }

            const std::size_t sepPos = line.find_first_of("=:");
            if (sepPos == std::string_view::npos || sepPos == 0 || sepPos + 1 >= line.size()) {
                continue;
            }

            // Extract identifier immediately before '=' or ':'
            std::size_t keyEnd = sepPos;
            while (keyEnd > 0 && (line[keyEnd - 1] == ' ' || line[keyEnd - 1] == '\t' ||
                                  line[keyEnd - 1] == '"' || line[keyEnd - 1] == '\'')) {
                --keyEnd;
            }
            std::size_t keyStart = keyEnd;
            while (keyStart > 0 && (std::isalnum(static_cast<unsigned char>(line[keyStart - 1])) ||
                                    line[keyStart - 1] == '_' || line[keyStart - 1] == '-')) {
                --keyStart;
            }
            if (keyStart >= keyEnd) {
                continue;
            }

            const std::string_view rawKey = line.substr(keyStart, keyEnd - keyStart);
            const std::string lowerKey = toLowerAscii(rawKey);

            // Extract value immediately after '=' or ':'
            std::size_t valStart = sepPos + 1;
            while (valStart < line.size() && (line[valStart] == ' ' || line[valStart] == '\t')) {
                ++valStart;
            }
            char quote = '\0';
            if (valStart < line.size() && (line[valStart] == '"' || line[valStart] == '\'')) {
                quote = line[valStart++];
            }
            std::size_t valEnd = valStart;
            while (valEnd < line.size()) {
                const char c = line[valEnd];
                if (quote != '\0') {
                    if (c == quote) break;
                } else {
                    if (std::isspace(static_cast<unsigned char>(c)) || c == ',' || c == ';' || c == ')') break;
                }
                ++valEnd;
            }
            const std::string_view val = line.substr(valStart, valEnd - valStart);
            if (val.size() < 6 || isLikelyPlaceholder(val)) {
                continue;
            }

            const std::string_view sepStr = line.substr(sepPos, 1);

            if (checkApiKey && !foundApiKey &&
                (lowerKey.find("api_key") != std::string::npos ||
                 lowerKey.find("apikey") != std::string::npos ||
                 lowerKey.find("api-key") != std::string::npos ||
                 lowerKey.find("access_token") != std::string::npos ||
                 lowerKey.find("auth_token") != std::string::npos ||
                 lowerKey.find("client_secret") != std::string::npos)) {
                if (val.size() >= 14 && shannonEntropy(val) >= 3.0) {
                    addFinding(
                        "SECRET_GENERIC_API_KEY",
                        "api_key_assignment",
                        "Possible API key or access token assignment detected",
                        Redactor::redactAssignment(rawKey, sepStr),
                        FindingSeverity::Critical,
                        FindingConfidence::High,
                        85);
                    foundApiKey = true;
                }
            } else if (checkPassword && !foundPassword &&
                       (lowerKey == "password" || lowerKey == "passwd" || lowerKey == "pwd" ||
                        lowerKey.ends_with("_password") || lowerKey.ends_with("_passwd") ||
                        lowerKey.ends_with("_secret") || lowerKey == "secret")) {
                if (val.size() >= 8) {
                    addFinding(
                        "SECRET_PASSWORD_ASSIGNMENT",
                        "password_assignment",
                        "Possible password or secret assignment detected",
                        Redactor::redactAssignment(rawKey, sepStr),
                        FindingSeverity::Critical,
                        FindingConfidence::Medium,
                        82);
                    foundPassword = true;
                }
            }
        }
    }
    if (isCancelled(cancel)) return findings;

    // 9. Unified custom patterns (Critical & Warning: supports keywords, wildcards '*', and IP/CIDR ranges)
    const bool runCustomCrit = config_.isRuleEnabled("CUSTOM_CRITICAL_PATTERN") && !config_.criticalPatterns.empty();
    const bool runCustomWarn = config_.isRuleEnabled("CUSTOM_WARNING_PATTERN") && !config_.warningPatterns.empty();
    if (runCustomCrit || runCustomWarn) {
        const std::string lowerText = toLowerAscii(text);
        bool needsIpScan = false;
        if (runCustomCrit) {
            for (const auto& p : config_.criticalPatterns) {
                if (isIpLikePattern(p)) { needsIpScan = true; break; }
            }
        }
        if (!needsIpScan && runCustomWarn) {
            for (const auto& p : config_.warningPatterns) {
                if (isIpLikePattern(p)) { needsIpScan = true; break; }
            }
        }
        const std::vector<ExtractedIp> extractedIps = needsIpScan
            ? extractIpv4Addresses(text, cancel)
            : std::vector<ExtractedIp>{};
        if (isCancelled(cancel)) return findings;

        if (runCustomCrit) {
            for (const auto& pat : config_.criticalPatterns) {
                std::string matched;
                bool isIpMatch = false;
                if (matchUnifiedPattern(lowerText, extractedIps, pat, matched, isIpMatch)) {
                    const auto effSev = config_.effectiveSeverity("CUSTOM_CRITICAL_PATTERN", FindingSeverity::Critical);
                    const int score = (effSev == FindingSeverity::Critical) ? 90 : 55;
                    addFinding(
                        "CUSTOM_CRITICAL_PATTERN",
                        isIpMatch ? "custom_critical_ip" : "custom_critical_pattern",
                        isIpMatch ? "Configured critical internal IP detected"
                                  : "Configured critical keyword/pattern detected",
                        isIpMatch ? matched : Redactor::redactToken(matched, 2, 2),
                        FindingSeverity::Critical,
                        FindingConfidence::High,
                        score);
                    break;
                }
            }
        }
        if (isCancelled(cancel)) return findings;

        if (runCustomWarn) {
            for (const auto& pat : config_.warningPatterns) {
                std::string matched;
                bool isIpMatch = false;
                if (matchUnifiedPattern(lowerText, extractedIps, pat, matched, isIpMatch)) {
                    const auto effSev = config_.effectiveSeverity("CUSTOM_WARNING_PATTERN", FindingSeverity::Warning);
                    const int score = (effSev == FindingSeverity::Critical) ? 85 : 55;
                    addFinding(
                        "CUSTOM_WARNING_PATTERN",
                        isIpMatch ? "custom_warning_ip" : "custom_warning_pattern",
                        isIpMatch ? "Configured warning internal IP detected"
                                  : "Configured warning keyword/pattern detected",
                        matched,
                        FindingSeverity::Warning,
                        FindingConfidence::Medium,
                        score);
                    break;
                }
            }
        }
    }
    if (isCancelled(cancel)) return findings;

    // 14. PERSONAL_DATA_EMAIL (fast '@' scan)
    if (config_.isRuleEnabled("PERSONAL_DATA_EMAIL")) {
        std::size_t search = 0;
        while (true) {
            const std::size_t at = text.find('@', search);
            if (at == std::string_view::npos) break;
            if (at > 0 && at + 3 < text.size()) {
                std::size_t localStart = at;
                while (localStart > 0 && (std::isalnum(static_cast<unsigned char>(text[localStart - 1])) ||
                                          text[localStart - 1] == '.' || text[localStart - 1] == '_' ||
                                          text[localStart - 1] == '-' || text[localStart - 1] == '+')) {
                    --localStart;
                }
                std::size_t domEnd = at + 1;
                bool hasDot = false;
                while (domEnd < text.size() && (std::isalnum(static_cast<unsigned char>(text[domEnd])) ||
                                                text[domEnd] == '.' || text[domEnd] == '-')) {
                    if (text[domEnd] == '.') hasDot = true;
                    ++domEnd;
                }
                const std::size_t localLen = at - localStart;
                const std::size_t domLen = domEnd - (at + 1);
                if (localLen >= 2 && domLen >= 4 && hasDot && text[at + 1] != '.' && text[domEnd - 1] != '.') {
                    const std::string_view email = text.substr(localStart, domEnd - localStart);
                    const std::string lowEmail = toLowerAscii(email);
                    if (lowEmail.find("@example.") == std::string::npos) {
                        addFinding(
                            "PERSONAL_DATA_EMAIL",
                            "personal_email",
                            "Possible email address detected",
                            Redactor::redactEmail(email),
                            FindingSeverity::Warning,
                            FindingConfidence::Low,
                            32);
                        break;
                    }
                }
            }
            search = at + 1;
        }
    }
    if (isCancelled(cancel)) return findings;

    // 15. PERSONAL_DATA_PHONE (bounded scan for international/formatted phone numbers)
    if (config_.isRuleEnabled("PERSONAL_DATA_PHONE")) {
        for (std::size_t i = 0; i < text.size(); ++i) {
            if ((i & 0xFFFF) == 0 && isCancelled(cancel)) return findings;
            if (text[i] != '+' && !isAsciiDigit(text[i]) && text[i] != '(') continue;
            if (i > 0 && std::isalnum(static_cast<unsigned char>(text[i - 1]))) continue;

            std::size_t end = i;
            int digits = 0;
            int separators = 0;
            while (end < text.size() && end - i < 20) {
                const char c = text[end];
                if (isAsciiDigit(c)) {
                    ++digits;
                } else if (c == '-' || c == ' ' || c == '(' || c == ')' || (c == '+' && end == i)) {
                    if (c == '-' || c == ' ' || c == '(' || c == ')') ++separators;
                } else {
                    break;
                }
                ++end;
            }
            const bool rightOk = (end == text.size()) || !std::isalnum(static_cast<unsigned char>(text[end]));
            if (rightOk && digits >= 10 && digits <= 15 && separators >= 2) {
                const std::string_view candidate = text.substr(i, end - i);
                // Avoid matching ISO dates like 2026-12-28 19:48:26
                if (candidate.find(':') == std::string_view::npos) {
                    addFinding(
                        "PERSONAL_DATA_PHONE",
                        "personal_phone",
                        "Possible phone number detected",
                        Redactor::redactPhone(candidate),
                        FindingSeverity::Warning,
                        FindingConfidence::Low,
                        32);
                    break;
                }
            }
            i = end;
        }
    }

    return findings;
}

} // namespace csg::analysis
