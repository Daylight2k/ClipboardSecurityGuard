#include "storage/EventRepository.h"

#include "common/Logger.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace csg::storage {

EventRepository::EventRepository(Database& database) : db_(database) {}

bool EventRepository::insertEvent(const SecurityEventRecord& record) {
    std::lock_guard lock(db_.mutex());
    if (!db_.isOpen()) return false;

    QJsonArray rulesArr;
    for (const auto& id : record.ruleIds) {
        rulesArr.append(QString::fromStdString(id));
    }

    const QString createdAt = record.createdAtUtc.empty()
                                  ? QDateTime::currentDateTimeUtc().toString(Qt::ISODate)
                                  : QString::fromStdString(record.createdAtUtc);

    // Defensive redaction pass before persistence (Rule 9).
    const std::string safeDetails = Logger::redactForLog(record.detailsRedacted);

    QSqlDatabase db = QSqlDatabase::database(db_.connectionName(), false);
    QSqlQuery q(db);
    q.prepare(
        "INSERT INTO security_events "
        "(created_at, event_type, risk_level, risk_score, destination_name, destination_executable, "
        " rule_ids_json, decision, content_fingerprint, clipboard_sequence, details_redacted, enforcement_status) "
        "VALUES (:ca, :et, :rl, :rs, :dn, :de, :rj, :dec, :fp, :seq, :det, :enf)");
    q.bindValue(":ca", createdAt);
    q.bindValue(":et", QString::fromStdString(record.eventType));
    q.bindValue(":rl", QString::fromStdString(record.riskLevel));
    q.bindValue(":rs", record.riskScore);
    q.bindValue(":dn", QString::fromStdString(record.destinationName));
    q.bindValue(":de", QString::fromStdString(record.destinationExecutable));
    q.bindValue(":rj", QString::fromUtf8(QJsonDocument(rulesArr).toJson(QJsonDocument::Compact)));
    q.bindValue(":dec", QString::fromStdString(record.decision));
    q.bindValue(":fp", QString::fromStdString(record.contentFingerprint));
    q.bindValue(":seq", static_cast<qint64>(record.clipboardSequence));
    q.bindValue(":det", QString::fromStdString(safeDetails));
    q.bindValue(":enf", QString::fromStdString(record.enforcementStatus));
    return q.exec();
}

std::vector<SecurityEventRecord> EventRepository::recentEvents(int limit) {
    std::vector<SecurityEventRecord> out;
    std::lock_guard lock(db_.mutex());
    if (!db_.isOpen()) return out;

    QSqlDatabase db = QSqlDatabase::database(db_.connectionName(), false);
    QSqlQuery q(db);
    q.prepare(
        "SELECT id, created_at, event_type, risk_level, risk_score, destination_name, destination_executable, "
        "rule_ids_json, decision, content_fingerprint, clipboard_sequence, details_redacted, enforcement_status "
        "FROM security_events ORDER BY id DESC LIMIT :lim");
    q.bindValue(":lim", limit);
    if (q.exec()) {
        while (q.next()) {
            SecurityEventRecord rec{};
            rec.id = q.value(0).toLongLong();
            rec.createdAtUtc = q.value(1).toString().toStdString();
            rec.eventType = q.value(2).toString().toStdString();
            rec.riskLevel = q.value(3).toString().toStdString();
            rec.riskScore = q.value(4).toInt();
            rec.destinationName = q.value(5).toString().toStdString();
            rec.destinationExecutable = q.value(6).toString().toStdString();

            const QJsonArray arr = QJsonDocument::fromJson(q.value(7).toString().toUtf8()).array();
            for (const auto& v : arr) {
                if (v.isString()) rec.ruleIds.push_back(v.toString().toStdString());
            }

            rec.decision = q.value(8).toString().toStdString();
            rec.contentFingerprint = q.value(9).toString().toStdString();
            rec.clipboardSequence = static_cast<std::uint32_t>(q.value(10).toLongLong());
            rec.detailsRedacted = q.value(11).toString().toStdString();
            rec.enforcementStatus = q.value(12).toString().toStdString();
            out.push_back(std::move(rec));
        }
    }
    return out;
}

DailyEventCounts EventRepository::todayCounts() {
    DailyEventCounts counts{};
    std::lock_guard lock(db_.mutex());
    if (!db_.isOpen()) return counts;

    const QString todayPrefix = QDateTime::currentDateTimeUtc().date().toString(Qt::ISODate) + "%";
    QSqlDatabase db = QSqlDatabase::database(db_.connectionName(), false);
    QSqlQuery q(db);
    q.prepare(
        "SELECT risk_level, COUNT(*) FROM security_events "
        "WHERE created_at LIKE :prefix GROUP BY risk_level");
    q.bindValue(":prefix", todayPrefix);
    if (q.exec()) {
        while (q.next()) {
            const QString level = q.value(0).toString();
            const int cnt = q.value(1).toInt();
            if (level == "Warning") counts.warningCount = cnt;
            else if (level == "Critical") counts.criticalCount = cnt;
        }
    }
    return counts;
}

int EventRepository::applyRetention(int retentionDays) {
    std::lock_guard lock(db_.mutex());
    if (!db_.isOpen() || retentionDays <= 0) return 0;

    const QString cutoff = QDateTime::currentDateTimeUtc().addDays(-retentionDays).toString(Qt::ISODate);
    QSqlDatabase db = QSqlDatabase::database(db_.connectionName(), false);
    QSqlQuery q(db);
    q.prepare("DELETE FROM security_events WHERE created_at < :cutoff");
    q.bindValue(":cutoff", cutoff);
    if (!q.exec()) return 0;
    return q.numRowsAffected();
}

bool EventRepository::clearHistory() {
    std::lock_guard lock(db_.mutex());
    if (!db_.isOpen()) return false;
    QSqlDatabase db = QSqlDatabase::database(db_.connectionName(), false);
    QSqlQuery q(db);
    return q.exec("DELETE FROM security_events");
}

} // namespace csg::storage
