#include "core/ContentGuardEngine.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>

namespace csg::core {

namespace {

bool isAsciiDigit(char c) noexcept { return c >= '0' && c <= '9'; }
bool isAsciiLower(char c) noexcept { return c >= 'a' && c <= 'z'; }
bool isAsciiUpper(char c) noexcept { return c >= 'A' && c <= 'Z'; }
bool isAsciiAlphaNum(char c) noexcept { return isAsciiDigit(c) || isAsciiLower(c) || isAsciiUpper(c); }

bool isTokenChar(char c) noexcept {
    return isAsciiAlphaNum(c) || c == '_' || c == '-' || c == '.' || c == '+' || c == '/' || c == '=';
}

bool isBase64UrlChar(char c) noexcept {
    return isAsciiAlphaNum(c) || c == '-' || c == '_';
}

bool isWildcardExpandChar(char c) noexcept {
    return !std::isspace(static_cast<unsigned char>(c)) &&
           c != '"' && c != '\'' && c != ',' && c != ';' &&
           c != '(' && c != ')' && c != '[' && c != ']' && c != '<' && c != '>';
}

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv.size(), '\0');
    for (std::size_t i = 0; i < sv.size(); ++i) {
        out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(sv[i])));
    }
    return out;
}

std::string_view trimAscii(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return sv;
}

bool isLikelyPlaceholder(std::string_view val) {
    if (val.size() < 4) return true;
    const std::string low = toLowerAscii(val);
    static constexpr std::array<std::string_view, 12> kPlaceholders = {
        "changeme", "placeholder", "example", "your_", "your-",
        "replace_me", "dummy", "sample", "xxxx", "****", "todo", "password"
    };
    for (const auto& ph : kPlaceholders) {
        if (low.find(ph) != std::string::npos) {
            return true;
        }
    }
    // All identical chars (e.g. "00000000" or "********")
    bool allSame = true;
    for (std::size_t i = 1; i < val.size(); ++i) {
        if (val[i] != val[0]) {
            allSame = false;
            break;
        }
    }
    return allSame;
}

bool parseIpv4(std::string_view sv, std::uint32_t& out) noexcept {
    std::uint32_t acc = 0;
    int octets = 0;
    std::size_t i = 0;
    while (i < sv.size() && octets < 4) {
        if (!isAsciiDigit(sv[i])) return false;
        int val = 0;
        int digits = 0;
        while (i < sv.size() && isAsciiDigit(sv[i])) {
            val = val * 10 + (sv[i] - '0');
            if (val > 255 || ++digits > 3) return false;
            ++i;
        }
        acc = (acc << 8) | static_cast<std::uint32_t>(val);
        ++octets;
        if (octets < 4) {
            if (i >= sv.size() || sv[i] != '.') return false;
            ++i;
        }
    }
    if (octets != 4 || i != sv.size()) return false;
    out = acc;
    return true;
}

bool isIpLikePattern(std::string_view rawPattern) noexcept {
    const std::string_view pat = trimAscii(rawPattern);
    if (pat.empty() || !isAsciiDigit(pat.front())) return false;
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

bool matchesIpRangePattern(std::string_view ip, std::uint32_t ipU32, std::string_view rawPattern) noexcept {
    const std::string_view pat = trimAscii(rawPattern);
    if (pat.empty()) return false;

    const std::size_t slashPos = pat.find('/');
    if (slashPos != std::string_view::npos) {
        std::uint32_t baseU32 = 0;
        const std::string_view bitsStr = pat.substr(slashPos + 1);
        if (!parseIpv4(pat.substr(0, slashPos), baseU32) || bitsStr.empty() || bitsStr.size() > 2) {
            return false;
        }
        int prefixLen = 0;
        for (char c : bitsStr) {
            if (!isAsciiDigit(c)) return false;
            prefixLen = prefixLen * 10 + (c - '0');
        }
        if (prefixLen < 0 || prefixLen > 32) return false;
        const std::uint32_t mask = (prefixLen == 0) ? 0u : (~0u << (32 - prefixLen));
        return (ipU32 & mask) == (baseU32 & mask);
    }

    std::string_view cleaned = pat;
    bool hadWildcard = false;
    while (!cleaned.empty() && (cleaned.back() == '*' || cleaned.back() == 'x' || cleaned.back() == 'X')) {
        cleaned.remove_suffix(1);
        hadWildcard = true;
    }
    if (cleaned.empty()) return false;

    const auto dotCount = std::count(cleaned.begin(), cleaned.end(), '.');
    if (!hadWildcard && dotCount == 3 && cleaned.back() != '.') {
        return ip == cleaned;
    }
    return ip.starts_with(cleaned);
}

struct ExtractedIp {
    std::size_t start = 0;
    std::size_t end = 0;
    std::string_view text;
    std::uint32_t value = 0;
};

std::vector<ExtractedIp> extractIpv4Addresses(std::string_view text) {
    std::vector<ExtractedIp> out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (!isAsciiDigit(text[i])) continue;
        if (i > 0 && (isAsciiAlphaNum(text[i - 1]) || text[i - 1] == '.')) continue;
        std::size_t end = i;
        int dots = 0;
        while (end < text.size() && end - i < 16 && (isAsciiDigit(text[end]) || text[end] == '.')) {
            if (text[end] == '.') ++dots;
            ++end;
        }
        if (dots == 3) {
            const bool rightOk = (end == text.size()) || (!isAsciiAlphaNum(text[end]) && text[end] != '.');
            const std::string_view candidate = text.substr(i, end - i);
            std::uint32_t ipU32 = 0;
            if (rightOk && parseIpv4(candidate, ipU32)) {
                out.push_back(ExtractedIp{i, end, candidate, ipU32});
            }
        }
        i = end;
    }
    return out;
}

void detectSecrets(std::string_view text, const std::string& lower, std::vector<MatchSpan>& spans) {
    // 1. PEM & OpenSSH Private Key blocks
    {
        std::size_t search = 0;
        while (search < text.size()) {
            const std::size_t pos = text.find("-----BEGIN ", search);
            if (pos == std::string_view::npos) break;
            const std::size_t headerEnd = text.find("-----", pos + 11);
            if (headerEnd != std::string_view::npos && headerEnd - pos < 64) {
                const std::string_view header = text.substr(pos, headerEnd - pos + 5);
                if (header.find("PRIVATE KEY") != std::string_view::npos) {
                    std::size_t blockEnd = text.find("-----END ", headerEnd + 5);
                    if (blockEnd != std::string_view::npos) {
                        const std::size_t tail = text.find("-----", blockEnd + 9);
                        blockEnd = (tail != std::string_view::npos) ? (tail + 5) : text.size();
                    } else {
                        blockEnd = headerEnd + 5;
                    }
                    spans.push_back({pos, blockEnd, DetectionCategory::Secret});
                    search = blockEnd;
                    continue;
                }
            }
            search = pos + 11;
        }
    }

    // 2. Database connection strings with embedded password (mask password only)
    {
        static constexpr std::array<std::string_view, 8> kSchemes = {
            "postgres://", "postgresql://", "mysql://", "mongodb://",
            "mongodb+srv://", "redis://", "rediss://", "amqp://"
        };
        for (const auto& scheme : kSchemes) {
            std::size_t search = 0;
            while (search < lower.size()) {
                const std::size_t p = lower.find(scheme, search);
                if (p == std::string::npos) break;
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
                        spans.push_back({p + colonPos + 1, p + atPos, DetectionCategory::Secret});
                    }
                }
                search = end;
            }
        }
    }

    // 3. Known Cloud / SaaS tokens & Generic API keys (sk-...)
    {
        static constexpr std::array<std::pair<std::string_view, std::size_t>, 12> kPrefixes = {{
            {"AKIA", 20},
            {"ASIA", 20},
            {"ghp_", 30},
            {"gho_", 30},
            {"ghu_", 30},
            {"ghs_", 30},
            {"ghr_", 30},
            {"glpat-", 20},
            {"xoxb-", 20},
            {"xoxp-", 20},
            {"sk_live_", 24},
            {"sk-", 24}
        }};
        for (const auto& [prefix, minLen] : kPrefixes) {
            std::size_t search = 0;
            while (search < text.size()) {
                const std::size_t p = text.find(prefix, search);
                if (p == std::string_view::npos) break;
                const bool leftOk = (p == 0) || !isAsciiAlphaNum(text[p - 1]);
                if (leftOk) {
                    std::size_t end = p + prefix.size();
                    while (end < text.size() && (isAsciiAlphaNum(text[end]) || text[end] == '_' || text[end] == '-')) {
                        ++end;
                    }
                    if (end - p >= minLen && !isLikelyPlaceholder(text.substr(p, end - p))) {
                        spans.push_back({p, end, DetectionCategory::Secret});
                        search = end;
                        continue;
                    }
                }
                search = p + prefix.size();
            }
        }
    }

    // 4. Authorization Bearer tokens (mask token part only)
    {
        std::size_t search = 0;
        while (search < lower.size()) {
            const std::size_t p = lower.find("bearer ", search);
            if (p == std::string::npos) break;
            std::size_t tokStart = p + 7;
            while (tokStart < text.size() && text[tokStart] == ' ') ++tokStart;
            std::size_t tokEnd = tokStart;
            while (tokEnd < text.size() && isTokenChar(text[tokEnd])) ++tokEnd;
            if (tokEnd - tokStart >= 16 && !isLikelyPlaceholder(text.substr(tokStart, tokEnd - tokStart))) {
                spans.push_back({tokStart, tokEnd, DetectionCategory::Secret});
            }
            search = tokEnd;
        }
    }

    // 5. Three-part JWT tokens (eyJ...)
    {
        std::size_t search = 0;
        while (search < text.size()) {
            const std::size_t p = text.find("eyJ", search);
            if (p == std::string_view::npos) break;
            const bool leftOk = (p == 0) || !isBase64UrlChar(text[p - 1]);
            if (leftOk) {
                std::size_t end = p;
                int dots = 0;
                std::size_t segLen = 0;
                bool valid = true;
                while (end < text.size()) {
                    if (text[end] == '.') {
                        if (segLen < 8) { valid = false; break; }
                        ++dots;
                        segLen = 0;
                    } else if (isBase64UrlChar(text[end])) {
                        ++segLen;
                    } else {
                        break;
                    }
                    ++end;
                }
                if (valid && dots == 2 && segLen >= 8 && end - p >= 40) {
                    spans.push_back({p, end, DetectionCategory::Secret});
                    search = end;
                    continue;
                }
            }
            search = p + 3;
        }
    }

    // 6. Password / secret / api_key / token assignments (mask value part only)
    {
        static constexpr std::array<std::string_view, 9> kKeys = {
            "password", "passwd", "pwd", "secret", "api_key",
            "apikey", "access_token", "auth_token", "private_key"
        };
        for (const auto& key : kKeys) {
            std::size_t search = 0;
            while (search < lower.size()) {
                const std::size_t p = lower.find(key, search);
                if (p == std::string::npos) break;
                const bool leftOk = (p == 0) || (!isAsciiAlphaNum(lower[p - 1]) && lower[p - 1] != '-');
                std::size_t cur = p + key.size();
                const bool rightKeyOk = (cur == lower.size()) || (!isAsciiAlphaNum(lower[cur]) && lower[cur] != '_');
                if (leftOk && rightKeyOk) {
                    while (cur < text.size() && (text[cur] == ' ' || text[cur] == '\t' || text[cur] == '"' || text[cur] == '\'')) {
                        ++cur;
                    }
                    if (cur < text.size() && (text[cur] == '=' || text[cur] == ':')) {
                        ++cur;
                        while (cur < text.size() && (text[cur] == ' ' || text[cur] == '\t')) ++cur;
                        char quote = '\0';
                        if (cur < text.size() && (text[cur] == '"' || text[cur] == '\'')) {
                            quote = text[cur++];
                        }
                        const std::size_t valStart = cur;
                        while (cur < text.size()) {
                            const char c = text[cur];
                            if (quote != '\0') {
                                if (c == quote || c == '\r' || c == '\n') break;
                            } else {
                                if (std::isspace(static_cast<unsigned char>(c)) || c == ',' || c == ';' || c == '"' || c == '\'' || c == ')' || c == '}') break;
                            }
                            ++cur;
                        }
                        const std::string_view val = text.substr(valStart, cur - valStart);
                        if (val.size() >= 6 && !isLikelyPlaceholder(val)) {
                            spans.push_back({valStart, cur, DetectionCategory::Secret});
                        }
                    }
                }
                search = p + key.size();
            }
        }
    }
}

void detectEmails(std::string_view text, std::vector<MatchSpan>& spans) {
    std::size_t search = 0;
    while (search < text.size()) {
        const std::size_t at = text.find('@', search);
        if (at == std::string_view::npos) break;
        if (at > 0 && at + 3 < text.size()) {
            std::size_t localStart = at;
            while (localStart > 0 && (isAsciiAlphaNum(text[localStart - 1]) ||
                                      text[localStart - 1] == '.' || text[localStart - 1] == '_' ||
                                      text[localStart - 1] == '-' || text[localStart - 1] == '+')) {
                --localStart;
            }
            std::size_t domEnd = at + 1;
            bool hasDot = false;
            while (domEnd < text.size() && (isAsciiAlphaNum(text[domEnd]) ||
                                            text[domEnd] == '.' || text[domEnd] == '-')) {
                if (text[domEnd] == '.') hasDot = true;
                ++domEnd;
            }
            const std::size_t localLen = at - localStart;
            const std::size_t domLen = domEnd - (at + 1);
            if (localLen >= 2 && domLen >= 4 && hasDot && text[at + 1] != '.' && text[domEnd - 1] != '.') {
                const std::string lowEmail = toLowerAscii(text.substr(localStart, domEnd - localStart));
                if (lowEmail.find("@example.") == std::string::npos) {
                    spans.push_back({localStart, domEnd, DetectionCategory::Email});
                    search = domEnd;
                    continue;
                }
            }
        }
        search = at + 1;
    }
}

void detectCustomPatterns(
    std::string_view text,
    const std::string& lower,
    const std::vector<std::string>& patterns,
    std::vector<MatchSpan>& spans) {
    if (patterns.empty()) return;

    bool needsIpScan = false;
    for (const auto& p : patterns) {
        if (isIpLikePattern(p)) {
            needsIpScan = true;
            break;
        }
    }
    const std::vector<ExtractedIp> ips = needsIpScan ? extractIpv4Addresses(text) : std::vector<ExtractedIp>{};

    for (const auto& rawPat : patterns) {
        const std::string_view pat = trimAscii(rawPat);
        if (pat.empty()) continue;

        if (isIpLikePattern(pat)) {
            for (const auto& ip : ips) {
                if (matchesIpRangePattern(ip.text, ip.value, pat)) {
                    spans.push_back({ip.start, ip.end, DetectionCategory::CustomPattern});
                }
            }
            continue;
        }

        const std::string lowPat = toLowerAscii(pat);
        if (lowPat.find('*') != std::string::npos) {
            const bool leadingStar = (lowPat.front() == '*');
            const bool trailingStar = (lowPat.back() == '*');
            std::vector<std::string_view> parts;
            std::size_t pos = 0;
            while (pos <= lowPat.size()) {
                const std::size_t star = lowPat.find('*', pos);
                const std::string_view part = (star == std::string::npos)
                    ? std::string_view(lowPat).substr(pos)
                    : std::string_view(lowPat).substr(pos, star - pos);
                if (!part.empty()) parts.push_back(part);
                if (star == std::string::npos) break;
                pos = star + 1;
            }
            if (parts.empty()) continue;

            std::size_t search = 0;
            while (search < lower.size()) {
                const std::size_t firstPos = lower.find(parts[0], search);
                if (firstPos == std::string::npos) break;

                std::size_t lineEnd = lower.find_first_of("\r\n", firstPos);
                if (lineEnd == std::string::npos) lineEnd = lower.size();
                const std::size_t maxEnd = std::min(lineEnd, firstPos + 256);

                std::size_t cur = firstPos + parts[0].size();
                bool ok = true;
                for (std::size_t i = 1; i < parts.size(); ++i) {
                    const std::size_t nextPos = lower.find(parts[i], cur);
                    if (nextPos == std::string::npos || nextPos + parts[i].size() > maxEnd) {
                        ok = false;
                        break;
                    }
                    cur = nextPos + parts[i].size();
                }

                if (ok) {
                    std::size_t spanStart = firstPos;
                    std::size_t spanEnd = cur;
                    if (leadingStar) {
                        while (spanStart > 0 && isWildcardExpandChar(text[spanStart - 1])) {
                            --spanStart;
                        }
                    }
                    if (trailingStar) {
                        while (spanEnd < lineEnd && isWildcardExpandChar(text[spanEnd])) {
                            ++spanEnd;
                        }
                    }
                    spans.push_back({spanStart, spanEnd, DetectionCategory::CustomPattern});
                    search = std::max(spanEnd, firstPos + 1);
                } else {
                    search = firstPos + 1;
                }
            }
            continue;
        }

        // Plain case-insensitive substring match (all occurrences)
        std::size_t search = 0;
        while (search < lower.size()) {
            const std::size_t p = lower.find(lowPat, search);
            if (p == std::string::npos) break;
            spans.push_back({p, p + lowPat.size(), DetectionCategory::CustomPattern});
            search = p + lowPat.size();
        }
    }
}

std::vector<std::size_t> utf8CharOffsets(std::string_view sv) {
    std::vector<std::size_t> offsets;
    offsets.reserve(sv.size() + 1);
    std::size_t i = 0;
    while (i < sv.size()) {
        offsets.push_back(i);
        const unsigned char c = static_cast<unsigned char>(sv[i]);
        std::size_t step = 1;
        if ((c & 0xE0) == 0xC0) step = 2;
        else if ((c & 0xF0) == 0xE0) step = 3;
        else if ((c & 0xF8) == 0xF0) step = 4;
        i = std::min(sv.size(), i + step);
    }
    offsets.push_back(sv.size());
    return offsets;
}

std::string buildPartialMask(std::string_view raw, DetectionCategory category) {
    // 1. Multi-line private key blocks: ALWAYS mask completely for safety.
    if (raw.find("-----BEGIN ") != std::string_view::npos || raw.find('\n') != std::string_view::npos) {
        return "***";
    }

    // 2. Email: cuong.le@company.vn -> cu****@c****.vn
    if (category == DetectionCategory::Email) {
        const std::size_t at = raw.find('@');
        if (at != std::string_view::npos && at > 0 && at + 2 < raw.size()) {
            const std::string_view local = raw.substr(0, at);
            const std::string_view domain = raw.substr(at + 1);
            const auto localOff = utf8CharOffsets(local);
            const std::size_t localChars = localOff.size() - 1;
            const std::size_t keepLocal = (localChars >= 3) ? 2 : 1;

            std::string out(local.substr(0, localOff[keepLocal]));
            out.append("****@");

            const std::size_t lastDot = domain.rfind('.');
            const auto domOff = utf8CharOffsets(domain);
            const std::size_t domChars = domOff.size() - 1;
            if (lastDot != std::string_view::npos && lastDot > 0 && domChars >= 2) {
                out.append(domain.substr(0, domOff[1]));
                out.append("****");
                out.append(domain.substr(lastDot));
            } else {
                out.append("****");
            }
            return out;
        }
    }

    // 3. IPv4 address: 192.168.1.50 -> 192.***.***.50
    std::uint32_t ipVal = 0;
    if (parseIpv4(raw, ipVal)) {
        const std::size_t firstDot = raw.find('.');
        const std::size_t lastDot = raw.rfind('.');
        if (firstDot != std::string_view::npos && lastDot != std::string_view::npos && firstDot < lastDot) {
            std::string out(raw.substr(0, firstDot));
            out.append(".***.***.");
            out.append(raw.substr(lastDot + 1));
            return out;
        }
    }

    // 4. Known API / Cloud / JWT prefixes: sk-proj-abc1234 -> sk-****1234
    static constexpr std::array<std::string_view, 13> kKnownPrefixes = {
        "sk_live_", "sk_test_", "glpat-", "xoxb-", "xoxp-",
        "ghp_", "gho_", "ghu_", "ghs_", "ghr_", "AKIA", "ASIA", "sk-"
    };
    for (const auto& prefix : kKnownPrefixes) {
        if (raw.starts_with(prefix) && raw.size() >= prefix.size() + 6) {
            std::string out(prefix);
            out.append("****");
            out.append(raw.substr(raw.size() - 4));
            return out;
        }
    }
    if (raw.starts_with("eyJ") && raw.size() >= 12) {
        std::string out("eyJ****");
        out.append(raw.substr(raw.size() - 4));
        return out;
    }

    // 5. General UTF-8-safe length-adaptive partial masking
    const auto offs = utf8CharOffsets(raw);
    const std::size_t charCount = offs.size() - 1;
    if (charCount <= 4) {
        return "***";
    }
    std::size_t keepStart = 1;
    std::size_t keepEnd = 1;
    if (charCount >= 12) {
        keepStart = 3;
        keepEnd = 4;
    } else if (charCount >= 8) {
        keepStart = 2;
        keepEnd = 2;
    }
    std::string out(raw.substr(0, offs[keepStart]));
    out.append("****");
    out.append(raw.substr(offs[charCount - keepEnd]));
    return out;
}

} // namespace

ContentGuardEngine::ContentGuardEngine(GuardConfig config) : config_(std::move(config)) {}

void ContentGuardEngine::setConfig(GuardConfig config) {
    config_ = std::move(config);
}

GuardResult ContentGuardEngine::analyzeAndMask(std::string_view utf8Text) const {
    GuardResult res{};
    if (utf8Text.empty()) {
        return res;
    }

    const std::string lower = toLowerAscii(utf8Text);
    std::vector<MatchSpan> spans;

    if (config_.detectSecrets) {
        detectSecrets(utf8Text, lower, spans);
    }
    if (config_.detectEmail) {
        detectEmails(utf8Text, spans);
    }
    if (!config_.customPatterns.empty()) {
        detectCustomPatterns(utf8Text, lower, config_.customPatterns, spans);
    }

    if (spans.empty()) {
        return res;
    }

    // Sort spans by start ascending, then length descending
    std::sort(spans.begin(), spans.end(), [](const MatchSpan& a, const MatchSpan& b) {
        if (a.start != b.start) return a.start < b.start;
        return a.end > b.end;
    });

    // Merge overlapping spans and count distinct masked items per category
    std::vector<MatchSpan> merged;
    merged.reserve(spans.size());
    for (const auto& s : spans) {
        if (s.start >= s.end || s.end > utf8Text.size()) continue;
        if (merged.empty() || s.start >= merged.back().end) {
            merged.push_back(s);
        } else if (s.end > merged.back().end) {
            merged.back().end = s.end;
        }
    }

    if (merged.empty()) {
        return res;
    }

    res.detected = true;
    res.maskedText.reserve(utf8Text.size());
    std::size_t cursor = 0;
    for (const auto& s : merged) {
        switch (s.category) {
            case DetectionCategory::Secret:        ++res.secretCount; break;
            case DetectionCategory::Email:         ++res.emailCount; break;
            case DetectionCategory::CustomPattern: ++res.customCount; break;
        }

        // Capture a clean single-line snippet of the detected text (deduplicated, bounded).
        std::string snippet;
        const std::string_view rawMatch = utf8Text.substr(s.start, s.end - s.start);
        snippet.reserve(std::min<std::size_t>(rawMatch.size(), 48));
        for (char c : rawMatch) {
            if (c == '\r' || c == '\n' || c == '\t') {
                if (!snippet.empty() && snippet.back() != ' ') snippet.push_back(' ');
            } else {
                snippet.push_back(c);
            }
            if (snippet.size() >= 42) {
                snippet.append("...");
                break;
            }
        }
        const std::string_view trimmed = trimAscii(snippet);
        if (!trimmed.empty()) {
            auto& targetVec =
                (s.category == DetectionCategory::Secret) ? res.secretItems :
                (s.category == DetectionCategory::Email)  ? res.emailItems :
                                                            res.customItems;
            std::string item(trimmed);
            if (std::find(targetVec.begin(), targetVec.end(), item) == targetVec.end()) {
                targetVec.push_back(std::move(item));
            }
        }

        if (s.start > cursor) {
            res.maskedText.append(utf8Text.substr(cursor, s.start - cursor));
        }
        if (config_.partialMask) {
            res.maskedText.append(buildPartialMask(rawMatch, s.category));
        } else {
            res.maskedText.append("***");
        }
        cursor = s.end;
    }
    if (cursor < utf8Text.size()) {
        res.maskedText.append(utf8Text.substr(cursor));
    }

    return res;
}

std::string ContentGuardEngine::maskCfHtml(std::string_view cfHtmlRaw) const {
    if (cfHtmlRaw.empty()) {
        return {};
    }

    // Locate the beginning of the actual HTML payload (after Windows CF_HTML header).
    const std::size_t htmlStart = cfHtmlRaw.find('<');
    if (htmlStart == std::string_view::npos) {
        return {};
    }
    const std::string_view body = cfHtmlRaw.substr(htmlStart);

    std::string maskedBody;
    maskedBody.reserve(body.size());

    bool inStyle = false;
    bool inScript = false;
    bool inHead = false;

    std::size_t i = 0;
    while (i < body.size()) {
        if (body[i] == '<') {
            // Preserve HTML comments verbatim (including <!--StartFragment-->, <!--EndFragment-->, Excel conditionals).
            if (body.substr(i, 4) == "<!--") {
                const std::size_t commentEnd = body.find("-->", i + 4);
                if (commentEnd == std::string_view::npos) {
                    maskedBody.append(body.substr(i));
                    break;
                }
                maskedBody.append(body.substr(i, (commentEnd + 3) - i));
                i = commentEnd + 3;
                continue;
            }

            const std::size_t tagEnd = body.find('>', i + 1);
            if (tagEnd == std::string_view::npos) {
                maskedBody.append(body.substr(i));
                break;
            }

            const std::string_view tag = body.substr(i, (tagEnd + 1) - i);
            maskedBody.append(tag);

            // Inspect tag name to track non-visible sections (<head>, <style>, <script>).
            std::size_t nameStart = i + 1;
            bool isClosing = false;
            if (nameStart < tagEnd && body[nameStart] == '/') {
                isClosing = true;
                ++nameStart;
            }
            std::size_t nameEnd = nameStart;
            while (nameEnd < tagEnd && isAsciiAlphaNum(body[nameEnd])) {
                ++nameEnd;
            }
            const std::string tagName = toLowerAscii(body.substr(nameStart, nameEnd - nameStart));
            if (tagName == "style") inStyle = !isClosing;
            else if (tagName == "script") inScript = !isClosing;
            else if (tagName == "head") inHead = !isClosing;

            i = tagEnd + 1;
        } else {
            const std::size_t nextTag = body.find('<', i);
            const std::size_t textEnd = (nextTag == std::string_view::npos) ? body.size() : nextTag;
            const std::string_view segment = body.substr(i, textEnd - i);

            if (!inStyle && !inScript && !inHead && !trimAscii(segment).empty()) {
                const GuardResult segRes = analyzeAndMask(segment);
                if (segRes.detected) {
                    maskedBody.append(segRes.maskedText);
                } else {
                    maskedBody.append(segment);
                }
            } else {
                maskedBody.append(segment);
            }
            i = textEnd;
        }
    }

    // Build a valid Windows CF_HTML header with exact 10-digit zero-padded byte offsets.
    // Header layout length is always 105 bytes:
    //   "Version:0.9\r\n" (13)
    // + "StartHTML:0000000000\r\n" (22)
    // + "EndHTML:0000000000\r\n" (20)
    // + "StartFragment:0000000000\r\n" (26)
    // + "EndFragment:0000000000\r\n" (24) = 105 bytes
    constexpr std::size_t kHeaderBytes = 105;
    const std::size_t startHtml = kHeaderBytes;
    const std::size_t endHtml = kHeaderBytes + maskedBody.size();

    constexpr std::string_view kStartFragMarker = "<!--StartFragment-->";
    constexpr std::string_view kEndFragMarker = "<!--EndFragment-->";

    std::size_t startFrag = startHtml;
    const std::size_t sfPos = maskedBody.find(kStartFragMarker);
    if (sfPos != std::string::npos) {
        startFrag = kHeaderBytes + sfPos + kStartFragMarker.size();
    }

    std::size_t endFrag = endHtml;
    const std::size_t efPos = maskedBody.find(kEndFragMarker);
    if (efPos != std::string::npos && kHeaderBytes + efPos >= startFrag) {
        endFrag = kHeaderBytes + efPos;
    }

    char header[128] = {};
    const int headerLen = std::snprintf(
        header,
        sizeof(header),
        "Version:0.9\r\n"
        "StartHTML:%010zu\r\n"
        "EndHTML:%010zu\r\n"
        "StartFragment:%010zu\r\n"
        "EndFragment:%010zu\r\n",
        startHtml,
        endHtml,
        startFrag,
        endFrag);

    if (headerLen <= 0) {
        return {};
    }

    std::string out;
    out.reserve(static_cast<std::size_t>(headerLen) + maskedBody.size());
    out.append(header, static_cast<std::size_t>(headerLen));
    out.append(maskedBody);
    return out;
}

void ContentGuardEngine::secureErase(std::string& s) noexcept {
    if (!s.empty()) {
        ::SecureZeroMemory(s.data(), s.size());
        s.clear();
    }
    s.shrink_to_fit();
}

} // namespace csg::core
