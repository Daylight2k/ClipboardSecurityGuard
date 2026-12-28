#pragma once

#include "policy/PolicyEngine.h"
#include "policy/TrustedAppStore.h"

#include <QSqlDatabase>

#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace csg::storage {

class Database {
public:
    Database();
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    // Opens a SQLite database at dbPath (or ":memory:" for tests) and runs migrations.
    [[nodiscard]] bool open(const std::filesystem::path& dbPath);
    void close();

    [[nodiscard]] bool isOpen() const noexcept { return open_; }
    [[nodiscard]] int schemaVersion() const;
    [[nodiscard]] std::string lastError() const;

    // Default user-scoped database path: %LOCALAPPDATA%\ClipboardSecurityGuard\csg.db
    [[nodiscard]] static std::filesystem::path defaultDatabasePath();

    // Settings persistence (stored in app_settings + detection_rules).
    bool saveSettings(const policy::AppSettings& settings);
    [[nodiscard]] policy::AppSettings loadSettings();

    // Trusted apps persistence (stored in trusted_apps).
    bool upsertTrustedApp(const policy::TrustedAppEntry& entry);
    bool removeTrustedApp(const std::wstring& normalizedPath);
    bool setTrustedAppEnabled(const std::wstring& normalizedPath, bool enabled);
    [[nodiscard]] std::vector<policy::TrustedAppEntry> loadTrustedApps();

    // Access underlying connection name & mutex for repositories.
    [[nodiscard]] const QString& connectionName() const noexcept { return connectionName_; }
    [[nodiscard]] std::mutex& mutex() noexcept { return mutex_; }

private:
    bool runMigrations();
    bool seedDefaultRulesIfEmpty();

    mutable std::mutex mutex_;
    QString connectionName_;
    bool open_ = false;
    std::string lastError_;
};

} // namespace csg::storage
