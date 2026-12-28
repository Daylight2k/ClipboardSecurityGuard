#include "common/Logger.h"

#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <regex>
#include <sstream>

namespace csg {

namespace {

const char* levelToString(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Debug:
            return "DEBUG";
        case LogLevel::Info:
            return "INFO";
        case LogLevel::Warning:
            return "WARN";
        case LogLevel::Error:
            return "ERROR";
    }
    return "INFO";
}

std::string formatUtcTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
    gmtime_s(&utc, &t);

    std::ostringstream oss;
    oss << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

} // namespace

Logger& Logger::instance() {
    static Logger inst;
    return inst;
}

void Logger::setMinLevel(LogLevel level) noexcept {
    std::lock_guard lock(mutex_);
    minLevel_ = level;
}

LogLevel Logger::minLevel() const noexcept {
    std::lock_guard lock(mutex_);
    return minLevel_;
}

void Logger::setSink(Sink sink) {
    std::lock_guard lock(mutex_);
    sink_ = std::move(sink);
}

bool Logger::setLogFile(const std::filesystem::path& filePath) {
    std::lock_guard lock(mutex_);
    try {
        if (filePath.has_parent_path()) {
            std::filesystem::create_directories(filePath.parent_path());
        }
        std::ofstream test(filePath, std::ios::app);
        if (!test.is_open()) {
            return false;
        }
        logFilePath_ = filePath;
        return true;
    } catch (...) {
        return false;
    }
}

void Logger::clearLogFile() {
    std::lock_guard lock(mutex_);
    logFilePath_.clear();
}

std::string Logger::redactForLog(std::string_view input) {
    std::string out(input);

    // 1. Redact PEM private key blocks using linear scan (no ReDoS, handles multiline & truncated blocks).
    std::size_t searchPos = 0;
    while (true) {
        const std::size_t beginPos = out.find("-----BEGIN ", searchPos);
        if (beginPos == std::string::npos) {
            break;
        }
        const std::size_t headerEnd = out.find("-----", beginPos + 11);
        if (headerEnd == std::string::npos) {
            break;
        }
        const std::string_view header(out.data() + beginPos, (headerEnd + 5) - beginPos);
        if (header.find("PRIVATE KEY") != std::string_view::npos) {
            const std::size_t endMarker = out.find("-----END ", headerEnd + 5);
            std::size_t eraseEnd = out.size();
            if (endMarker != std::string::npos) {
                const std::size_t endMarkerClose = out.find("-----", endMarker + 9);
                if (endMarkerClose != std::string::npos) {
                    eraseEnd = endMarkerClose + 5;
                }
            }
            constexpr std::string_view kReplacement = "[PRIVATE KEY CONTENT REDACTED]";
            out.replace(beginPos, eraseEnd - beginPos, kReplacement);
            searchPos = beginPos + kReplacement.size();
        } else {
            searchPos = headerEnd + 5;
        }
    }

    // 2. Redact Bearer tokens.
    static const std::regex kBearer(
        R"((Bearer\s+)[A-Za-z0-9\-._~+/]+=*)",
        std::regex::ECMAScript | std::regex::icase);
    out = std::regex_replace(out, kBearer, "$1[REDACTED]");

    // 3. Redact password/secret/token/api_key assignments (including prefixed keys like db_password=).
    static const std::regex kSecretAssign(
        R"(\b([A-Za-z0-9_-]*(?:password|passwd|pwd|secret|api[_-]?key|access[_-]?token|auth[_-]?token)\s*[:=]\s*)([^\s,;'"`]+))",
        std::regex::ECMAScript | std::regex::icase);
    out = std::regex_replace(out, kSecretAssign, "$1[REDACTED]");

    // 4. Redact common prefixed API keys (e.g. sk-..., ghp_..., AKIA...).
    static const std::regex kPrefixedKeys(
        R"(\b(sk-|ghp_|gho_|glpat-|xox[baprs]-|AKIA)[A-Za-z0-9_\-]{8,}\b)",
        std::regex::ECMAScript);
    out = std::regex_replace(out, kPrefixedKeys, "$1[REDACTED]");

    return out;
}

void Logger::log(LogLevel level, std::string_view component, std::string_view message) {
    Sink sinkCopy;
    std::filesystem::path fileCopy;
    {
        std::lock_guard lock(mutex_);
        if (static_cast<int>(level) < static_cast<int>(minLevel_)) {
            return;
        }
        sinkCopy = sink_;
        fileCopy = logFilePath_;
    }

    const std::string safeMessage = redactForLog(message);

    std::ostringstream line;
    line << formatUtcTimestamp()
         << " [" << levelToString(level) << "]"
         << " [" << component << "] "
         << safeMessage;
    const std::string formatted = line.str();

    if (sinkCopy) {
        sinkCopy(level, formatted);
    }

    if (!fileCopy.empty()) {
        std::lock_guard lock(mutex_);
        std::ofstream ofs(fileCopy, std::ios::app);
        if (ofs.is_open()) {
            ofs << formatted << '\n';
        }
    }
}

} // namespace csg
