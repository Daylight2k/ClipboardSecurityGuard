#pragma once

#include "storage/Database.h"

#include <cstdint>
#include <string>
#include <vector>

namespace csg::storage {

struct SecurityEventRecord {
    std::int64_t id = 0;
    std::string createdAtUtc;
    std::string eventType;           // e.g. "clipboard_analyzed", "paste_attempt"
    std::string riskLevel;           // "Safe", "Warning", "Critical", "Unknown", "Unsupported"
    int riskScore = 0;
    std::string destinationName;
    std::string destinationExecutable;
    std::vector<std::string> ruleIds;
    std::string decision;            // "allowed", "approved_once", "cancelled", "invalidated", "monitor_only"
    std::string contentFingerprint;  // Keyed HMAC-SHA256 hex digest
    std::uint32_t clipboardSequence = 0;
    std::string detailsRedacted;     // Redacted summary/previews ONLY (never raw clipboard text)
    std::string enforcementStatus;
};

struct DailyEventCounts {
    int warningCount = 0;
    int criticalCount = 0;
};

class EventRepository {
public:
    explicit EventRepository(Database& database);

    bool insertEvent(const SecurityEventRecord& record);
    [[nodiscard]] std::vector<SecurityEventRecord> recentEvents(int limit = 100);
    [[nodiscard]] DailyEventCounts todayCounts();
    int applyRetention(int retentionDays);
    bool clearHistory();

private:
    Database& db_;
};

} // namespace csg::storage
