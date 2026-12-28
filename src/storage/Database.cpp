#include "storage/Database.h"

#include "analysis/RuleEngine.h"
#include "common/Constants.h"
#include "common/Logger.h"

#include <Windows.h>
#include <ShlObj.h>

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <atomic>

namespace csg::storage {

namespace {

std::atomic<std::uint64_t> g_connCounter{0};

QString utcNowIso() {
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

QJsonArray toJsonArray(const std::vector<std::string>& items) {
    QJsonArray arr;
    for (const auto& s : items) {
        arr.append(QString::fromStdString(s));
    }
    return arr;
}

std::vector<std::string> fromJsonArray(const QJsonArray& arr) {
    std::vector<std::string> out;
    out.reserve(static_cast<std::size_t>(arr.size()));
    for (const auto& v : arr) {
        if (v.isString()) {
            out.push_back(v.toString().toStdString());
        }
    }
    return out;
}

} // namespace

Database::Database() {
    const auto id = g_connCounter.fetch_add(1, std::memory_order_relaxed) + 1;
    connectionName_ = QString("csg_sqlite_%1").arg(id);
}

Database::~Database() {
    close();
}

std::filesystem::path Database::defaultDatabasePath() {
    PWSTR localAppData = nullptr;
    std::filesystem::path base;
    if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)) && localAppData != nullptr) {
        base = std::filesystem::path(localAppData);
        ::CoTaskMemFree(localAppData);
    } else {
        base = std::filesystem::temp_directory_path();
    }
    return base / constants::kAppNameW / L"csg.db";
}

bool Database::open(const std::filesystem::path& dbPath) {
    std::lock_guard lock(mutex_);
    if (open_) {
        return true;
    }

    const QString pathStr = QString::fromStdWString(dbPath.wstring());
    if (pathStr != ":memory:" && dbPath.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(dbPath.parent_path(), ec);
    }

    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connectionName_);
    db.setDatabaseName(pathStr);
    if (!db.open()) {
        lastError_ = db.lastError().text().toStdString();
        QSqlDatabase::removeDatabase(connectionName_);
        return false;
    }

    {
        QSqlQuery pragma(db);
        pragma.exec("PRAGMA journal_mode=WAL;");
        pragma.exec("PRAGMA foreign_keys=ON;");
    }

    open_ = true;
    if (!runMigrations()) {
        open_ = false;
        db.close();
        QSqlDatabase::removeDatabase(connectionName_);
        return false;
    }

    seedDefaultRulesIfEmpty();
    return true;
}

void Database::close() {
    std::lock_guard lock(mutex_);
    if (!open_) {
        return;
    }
    {
        QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
        if (db.isValid()) {
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(connectionName_);
    open_ = false;
}

int Database::schemaVersion() const {
    std::lock_guard lock(mutex_);
    if (!open_) {
        return 0;
    }
    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    QSqlQuery q(db);
    if (q.exec("SELECT MAX(version) FROM schema_version") && q.next()) {
        return q.value(0).toInt();
    }
    return 0;
}

std::string Database::lastError() const {
    std::lock_guard lock(mutex_);
    return lastError_;
}

bool Database::runMigrations() {
    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    if (!db.transaction()) {
        lastError_ = db.lastError().text().toStdString();
        return false;
    }

    const std::vector<const char*> statements = {
        "CREATE TABLE IF NOT EXISTS schema_version ("
        "  version INTEGER NOT NULL"
        ");",

        "CREATE TABLE IF NOT EXISTS app_settings ("
        "  key TEXT PRIMARY KEY,"
        "  value_json TEXT NOT NULL,"
        "  updated_at TEXT NOT NULL"
        ");",

        "CREATE TABLE IF NOT EXISTS trusted_apps ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  display_name TEXT NOT NULL,"
        "  executable_path TEXT NOT NULL,"
        "  normalized_path TEXT NOT NULL UNIQUE,"
        "  enabled INTEGER NOT NULL,"
        "  note TEXT,"
        "  created_at TEXT NOT NULL,"
        "  updated_at TEXT NOT NULL"
        ");",

        "CREATE TABLE IF NOT EXISTS detection_rules ("
        "  rule_id TEXT PRIMARY KEY,"
        "  name TEXT NOT NULL,"
        "  description TEXT NOT NULL,"
        "  severity TEXT NOT NULL,"
        "  enabled INTEGER NOT NULL,"
        "  threshold INTEGER NOT NULL,"
        "  config_json TEXT NOT NULL,"
        "  updated_at TEXT NOT NULL"
        ");",

        // Master Spec Section 9.1: NEVER store raw clipboard text.
        "CREATE TABLE IF NOT EXISTS security_events ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  created_at TEXT NOT NULL,"
        "  event_type TEXT NOT NULL,"
        "  risk_level TEXT NOT NULL,"
        "  risk_score INTEGER NOT NULL,"
        "  destination_name TEXT,"
        "  destination_executable TEXT,"
        "  rule_ids_json TEXT NOT NULL,"
        "  decision TEXT,"
        "  content_fingerprint TEXT,"
        "  clipboard_sequence INTEGER,"
        "  details_redacted TEXT,"
        "  enforcement_status TEXT NOT NULL"
        ");",

        "CREATE INDEX IF NOT EXISTS idx_security_events_created_at ON security_events(created_at);"
    };

    for (const char* sql : statements) {
        QSqlQuery q(db);
        if (!q.exec(sql)) {
            lastError_ = q.lastError().text().toStdString();
            db.rollback();
            return false;
        }
    }

    QSqlQuery verCheck(db);
    int currentVer = 0;
    if (verCheck.exec("SELECT MAX(version) FROM schema_version") && verCheck.next()) {
        currentVer = verCheck.value(0).toInt();
    }
    if (currentVer < constants::kDatabaseSchemaVersion) {
        QSqlQuery ins(db);
        ins.prepare("INSERT INTO schema_version(version) VALUES (:v)");
        ins.bindValue(":v", constants::kDatabaseSchemaVersion);
        if (!ins.exec()) {
            lastError_ = ins.lastError().text().toStdString();
            db.rollback();
            return false;
        }
    }

    if (!db.commit()) {
        lastError_ = db.lastError().text().toStdString();
        return false;
    }
    return true;
}

bool Database::seedDefaultRulesIfEmpty() {
    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    QSqlQuery countQ(db);
    if (countQ.exec("SELECT COUNT(*) FROM detection_rules") && countQ.next() && countQ.value(0).toInt() > 0) {
        return true;
    }

    const QString now = utcNowIso();
    for (const auto& rule : analysis::RuleEngine::defaultCatalog()) {
        QSqlQuery q(db);
        q.prepare(
            "INSERT OR IGNORE INTO detection_rules "
            "(rule_id, name, description, severity, enabled, threshold, config_json, updated_at) "
            "VALUES (:id, :name, :desc, :sev, :en, :thr, :cfg, :upd)");
        q.bindValue(":id", QString::fromStdString(rule.ruleId));
        q.bindValue(":name", QString::fromStdString(rule.name));
        q.bindValue(":desc", QString::fromStdString(rule.description));
        q.bindValue(":sev", rule.defaultSeverity == FindingSeverity::Critical ? "critical" : "warning");
        q.bindValue(":en", rule.enabledByDefault ? 1 : 0);
        q.bindValue(":thr", rule.defaultScore);
        q.bindValue(":cfg", "{}");
        q.bindValue(":upd", now);
        q.exec();
    }
    return true;
}

bool Database::saveSettings(const policy::AppSettings& rawSettings) {
    policy::AppSettings s = rawSettings;
    s.validate();

    std::lock_guard lock(mutex_);
    if (!open_) return false;

    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    if (!db.transaction()) return false;

    const QString now = utcNowIso();
    auto putSetting = [&](const QString& key, const QJsonObject& obj) -> bool {
        QSqlQuery q(db);
        q.prepare(
            "INSERT INTO app_settings(key, value_json, updated_at) VALUES (:k, :v, :u) "
            "ON CONFLICT(key) DO UPDATE SET value_json=excluded.value_json, updated_at=excluded.updated_at");
        q.bindValue(":k", key);
        q.bindValue(":v", QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
        q.bindValue(":u", now);
        if (!q.exec()) {
            lastError_ = q.lastError().text().toStdString();
            return false;
        }
        return true;
    };

    QJsonObject general;
    general["start_with_windows"] = s.startWithWindows;
    general["start_monitoring"] = s.startMonitoring;
    general["show_tray_notifications"] = s.showTrayNotifications;
    general["language"] = QString::fromStdString(s.language);

    QJsonObject pol;
    pol["protection_mode"] = (s.protectionMode == policy::ProtectionMode::CopyGuard) ? "copy" : "paste";
    pol["unknown_destination_is_external"] = s.unknownDestinationIsExternal;
    pol["warning_action"] = (s.warningAction == policy::PolicyAction::Confirm) ? "confirm" : "allow";
    pol["critical_action"] = (s.criticalAction == policy::PolicyAction::Confirm) ? "confirm" : "allow";
    pol["approval_ttl_ms"] = s.approvalTtlMs;

    QJsonObject analysisObj;
    analysisObj["max_text_bytes"] = static_cast<qint64>(s.maxTextBytes);
    analysisObj["safe_max_score"] = s.safeMaxScore;
    analysisObj["warning_max_score"] = s.warningMaxScore;
    analysisObj["internal_dns_suffixes"] = toJsonArray(s.ruleConfig.internalDnsSuffixes);
    analysisObj["internal_domains"] = toJsonArray(s.ruleConfig.internalDomains);
    analysisObj["confidential_markers"] = toJsonArray(s.ruleConfig.confidentialMarkers);
    analysisObj["critical_keywords"] = toJsonArray(s.ruleConfig.criticalKeywords);
    analysisObj["code_repository_paths"] = toJsonArray(s.ruleConfig.codeRepositoryPaths);

    QJsonObject history;
    history["enabled"] = s.historyEnabled;
    history["retention_days"] = s.retentionDays;
    history["store_raw_clipboard"] = false;

    if (!putSetting("general", general) ||
        !putSetting("policy", pol) ||
        !putSetting("analysis", analysisObj) ||
        !putSetting("history", history)) {
        db.rollback();
        return false;
    }

    for (const auto& rule : analysis::RuleEngine::defaultCatalog()) {
        const bool enabled = s.ruleConfig.isRuleEnabled(rule.ruleId, rule.enabledByDefault);
        const FindingSeverity sev = s.ruleConfig.effectiveSeverity(rule.ruleId, rule.defaultSeverity);
        QSqlQuery q(db);
        q.prepare(
            "INSERT INTO detection_rules "
            "(rule_id, name, description, severity, enabled, threshold, config_json, updated_at) "
            "VALUES (:id, :name, :desc, :sev, :en, :thr, '{}', :upd) "
            "ON CONFLICT(rule_id) DO UPDATE SET severity=excluded.severity, enabled=excluded.enabled, updated_at=excluded.updated_at");
        q.bindValue(":id", QString::fromStdString(rule.ruleId));
        q.bindValue(":name", QString::fromStdString(rule.name));
        q.bindValue(":desc", QString::fromStdString(rule.description));
        q.bindValue(":sev", sev == FindingSeverity::Critical ? "critical" : "warning");
        q.bindValue(":en", enabled ? 1 : 0);
        q.bindValue(":thr", rule.defaultScore);
        q.bindValue(":upd", now);
        if (!q.exec()) {
            lastError_ = q.lastError().text().toStdString();
            db.rollback();
            return false;
        }
    }

    return db.commit();
}

policy::AppSettings Database::loadSettings() {
    policy::AppSettings s;
    std::lock_guard lock(mutex_);
    if (!open_) {
        s.validate();
        return s;
    }

    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    QSqlQuery q(db);
    if (q.exec("SELECT key, value_json FROM app_settings")) {
        while (q.next()) {
            const QString key = q.value(0).toString();
            const QJsonObject obj = QJsonDocument::fromJson(q.value(1).toString().toUtf8()).object();
            if (key == "general") {
                s.startWithWindows = obj.value("start_with_windows").toBool(s.startWithWindows);
                s.startMonitoring = obj.value("start_monitoring").toBool(s.startMonitoring);
                s.showTrayNotifications = obj.value("show_tray_notifications").toBool(s.showTrayNotifications);
                s.language = obj.value("language").toString(QString::fromStdString(s.language)).toStdString();
            } else if (key == "policy") {
                s.protectionMode = (obj.value("protection_mode").toString("paste") == "copy")
                                       ? policy::ProtectionMode::CopyGuard
                                       : policy::ProtectionMode::PasteGuard;
                s.unknownDestinationIsExternal = obj.value("unknown_destination_is_external").toBool(s.unknownDestinationIsExternal);
                s.warningAction = (obj.value("warning_action").toString("confirm") == "allow")
                                      ? policy::PolicyAction::Allow
                                      : policy::PolicyAction::Confirm;
                s.criticalAction = (obj.value("critical_action").toString("confirm") == "allow")
                                       ? policy::PolicyAction::Allow
                                       : policy::PolicyAction::Confirm;
                s.approvalTtlMs = obj.value("approval_ttl_ms").toInt(s.approvalTtlMs);
            } else if (key == "analysis") {
                s.maxTextBytes = static_cast<std::size_t>(obj.value("max_text_bytes").toInteger(static_cast<qint64>(s.maxTextBytes)));
                s.safeMaxScore = obj.value("safe_max_score").toInt(s.safeMaxScore);
                s.warningMaxScore = obj.value("warning_max_score").toInt(s.warningMaxScore);
                if (obj.contains("internal_dns_suffixes")) {
                    s.ruleConfig.internalDnsSuffixes = fromJsonArray(obj.value("internal_dns_suffixes").toArray());
                }
                if (obj.contains("internal_domains")) {
                    s.ruleConfig.internalDomains = fromJsonArray(obj.value("internal_domains").toArray());
                }
                if (obj.contains("confidential_markers")) {
                    s.ruleConfig.confidentialMarkers = fromJsonArray(obj.value("confidential_markers").toArray());
                }
                if (obj.contains("critical_keywords")) {
                    s.ruleConfig.criticalKeywords = fromJsonArray(obj.value("critical_keywords").toArray());
                }
                if (obj.contains("code_repository_paths")) {
                    s.ruleConfig.codeRepositoryPaths = fromJsonArray(obj.value("code_repository_paths").toArray());
                }
            } else if (key == "history") {
                s.historyEnabled = obj.value("enabled").toBool(s.historyEnabled);
                s.retentionDays = obj.value("retention_days").toInt(s.retentionDays);
            }
        }
    }

    QSqlQuery rq(db);
    if (rq.exec("SELECT rule_id, severity, enabled FROM detection_rules")) {
        while (rq.next()) {
            const std::string id = rq.value(0).toString().toStdString();
            const QString sev = rq.value(1).toString();
            const bool en = rq.value(2).toInt() != 0;
            s.ruleConfig.ruleEnabled[id] = en;
            s.ruleConfig.severityOverrides[id] =
                (sev == "critical") ? FindingSeverity::Critical : FindingSeverity::Warning;
        }
    }

    s.validate();
    return s;
}

bool Database::upsertTrustedApp(const policy::TrustedAppEntry& entry) {
    std::lock_guard lock(mutex_);
    if (!open_ || entry.normalizedPath.empty()) return false;

    const QString now = utcNowIso();
    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    QSqlQuery q(db);
    q.prepare(
        "INSERT INTO trusted_apps "
        "(display_name, executable_path, normalized_path, enabled, note, created_at, updated_at) "
        "VALUES (:dn, :ep, :np, :en, :note, :ca, :ua) "
        "ON CONFLICT(normalized_path) DO UPDATE SET "
        "display_name=excluded.display_name, executable_path=excluded.executable_path, "
        "enabled=excluded.enabled, note=excluded.note, updated_at=excluded.updated_at");
    q.bindValue(":dn", QString::fromStdString(entry.displayName));
    q.bindValue(":ep", QString::fromStdWString(entry.executablePath));
    q.bindValue(":np", QString::fromStdWString(entry.normalizedPath));
    q.bindValue(":en", entry.enabled ? 1 : 0);
    q.bindValue(":note", QString::fromStdString(entry.note));
    q.bindValue(":ca", now);
    q.bindValue(":ua", now);
    if (!q.exec()) {
        lastError_ = q.lastError().text().toStdString();
        return false;
    }
    return true;
}

bool Database::removeTrustedApp(const std::wstring& normalizedPath) {
    std::lock_guard lock(mutex_);
    if (!open_) return false;
    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    QSqlQuery q(db);
    q.prepare("DELETE FROM trusted_apps WHERE normalized_path = :np");
    q.bindValue(":np", QString::fromStdWString(normalizedPath));
    return q.exec();
}

bool Database::setTrustedAppEnabled(const std::wstring& normalizedPath, bool enabled) {
    std::lock_guard lock(mutex_);
    if (!open_) return false;
    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    QSqlQuery q(db);
    q.prepare("UPDATE trusted_apps SET enabled = :en, updated_at = :ua WHERE normalized_path = :np");
    q.bindValue(":en", enabled ? 1 : 0);
    q.bindValue(":ua", utcNowIso());
    q.bindValue(":np", QString::fromStdWString(normalizedPath));
    return q.exec();
}

std::vector<policy::TrustedAppEntry> Database::loadTrustedApps() {
    std::vector<policy::TrustedAppEntry> out;
    std::lock_guard lock(mutex_);
    if (!open_) return out;

    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    QSqlQuery q(db);
    if (q.exec("SELECT id, display_name, executable_path, normalized_path, enabled, note, created_at, updated_at "
               "FROM trusted_apps ORDER BY display_name ASC")) {
        while (q.next()) {
            policy::TrustedAppEntry e{};
            e.id = q.value(0).toLongLong();
            e.displayName = q.value(1).toString().toStdString();
            e.executablePath = q.value(2).toString().toStdWString();
            e.normalizedPath = q.value(3).toString().toStdWString();
            e.enabled = q.value(4).toInt() != 0;
            e.note = q.value(5).toString().toStdString();
            e.createdAtUtc = q.value(6).toString().toStdString();
            e.updatedAtUtc = q.value(7).toString().toStdString();
            out.push_back(std::move(e));
        }
    }
    return out;
}

} // namespace csg::storage
