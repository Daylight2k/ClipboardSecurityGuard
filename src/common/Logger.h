#pragma once

#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>

namespace csg {

enum class LogLevel {
    Debug = 0,
    Info = 1,
    Warning = 2,
    Error = 3
};

class Logger {
public:
    using Sink = std::function<void(LogLevel, std::string_view)>;

    static Logger& instance();

    void setMinLevel(LogLevel level) noexcept;
    [[nodiscard]] LogLevel minLevel() const noexcept;

    void setSink(Sink sink);
    bool setLogFile(const std::filesystem::path& filePath);
    void clearLogFile();

    void log(LogLevel level, std::string_view component, std::string_view message);

    void debug(std::string_view component, std::string_view message) { log(LogLevel::Debug, component, message); }
    void info(std::string_view component, std::string_view message) { log(LogLevel::Info, component, message); }
    void warn(std::string_view component, std::string_view message) { log(LogLevel::Warning, component, message); }
    void error(std::string_view component, std::string_view message) { log(LogLevel::Error, component, message); }

    // Defensive redaction pass to guarantee secrets never leak into logs.
    [[nodiscard]] static std::string redactForLog(std::string_view input);

private:
    Logger() = default;

    mutable std::mutex mutex_;
    LogLevel minLevel_ = LogLevel::Info;
    Sink sink_;
    std::filesystem::path logFilePath_;
};

} // namespace csg
