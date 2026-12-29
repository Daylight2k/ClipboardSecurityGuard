#include "policy/PolicyEngine.h"
#include "policy/TrustedAppStore.h"
#include "storage/Database.h"
#include "storage/EventRepository.h"

#include <QCoreApplication>

#include <iostream>
#include <string>

namespace {

int g_failures = 0;

void expect(bool condition, const char* expr, int line) {
    if (!condition) {
        std::cerr << "[FAIL] Line " << line << ": " << expr << "\n";
        ++g_failures;
    }
}

#define CSG_EXPECT(cond) expect((cond), #cond, __LINE__)

void testTrustedAppStore() {
    using namespace csg;
    using namespace csg::policy;

    TrustedAppStore store;

    TrustedAppEntry e{};
    e.displayName = "Notepad";
    e.executablePath = L"C:\\Windows\\System32\\notepad.exe";
    e.enabled = true;
    const auto norm = store.upsert(e);
    CSG_EXPECT(norm == L"c:\\windows\\system32\\notepad.exe");

    // Exact normalized path matches (case-insensitive)
    ProcessIdentity pMatch{};
    pMatch.resolved = true;
    pMatch.executablePath = L"C:/WINDOWS/System32/NOTEPAD.EXE";
    pMatch.normalizedPath = L"c:\\windows\\system32\\notepad.exe";
    CSG_EXPECT(store.isTrusted(pMatch));

    // Spoofed executable with same name in different path MUST NOT be trusted
    ProcessIdentity pSpoof{};
    pSpoof.resolved = true;
    pSpoof.executableName = L"notepad.exe";
    pSpoof.executablePath = L"C:\\Users\\Public\\notepad.exe";
    pSpoof.normalizedPath = L"c:\\users\\public\\notepad.exe";
    CSG_EXPECT(!store.isTrusted(pSpoof));

    // Unknown process MUST NOT be trusted
    ProcessIdentity pUnknown{};
    pUnknown.resolved = false;
    CSG_EXPECT(!store.isTrusted(pUnknown));

    // Disabling trusted app revokes trust immediately
    CSG_EXPECT(store.setEnabled(norm, false));
    CSG_EXPECT(!store.isTrusted(pMatch));

    // Temp directory warning helper
    CSG_EXPECT(TrustedAppStore::isWritableTempPath(L"c:\\users\\alice\\appdata\\local\\temp\\evil.exe"));
    CSG_EXPECT(!TrustedAppStore::isWritableTempPath(L"c:\\program files\\app\\app.exe"));
}

void testPolicyEngineMatrix() {
    using namespace csg;
    using namespace csg::policy;

    TrustedAppStore store;
    TrustedAppEntry trusted{};
    trusted.displayName = "VS Code";
    trusted.executablePath = L"C:\\Program Files\\Microsoft VS Code\\Code.exe";
    trusted.enabled = true;
    store.upsert(trusted);

    PolicyEngine engine;
    AppSettings s;
    s.approvalTtlMs = -10; // invalid -> should clamp to 30000
    s.retentionDays = 999; // invalid -> should clamp to 30
    s.language = "fr";     // unsupported -> should clamp to "en"
    s.storeRawClipboard = true; // must be forced false
    engine.setSettings(s);

    CSG_EXPECT(engine.settings().approvalTtlMs == 30000);
    CSG_EXPECT(engine.settings().retentionDays == 30);
    CSG_EXPECT(engine.settings().language == "en");
    CSG_EXPECT(!engine.settings().storeRawClipboard);

    ProcessIdentity trustedProc{};
    trustedProc.resolved = true;
    trustedProc.normalizedPath = L"c:\\program files\\microsoft vs code\\code.exe";

    ProcessIdentity externalProc{};
    externalProc.resolved = true;
    externalProc.normalizedPath = L"c:\\program files\\google\\chrome\\application\\chrome.exe";

    ProcessIdentity unknownProc{};
    unknownProc.resolved = false;

    ClipboardSnapshot safeSnap{};
    safeSnap.riskLevel = RiskLevel::Safe;

    ClipboardSnapshot warnSnap{};
    warnSnap.riskLevel = RiskLevel::Warning;
    warnSnap.riskScore = 45;

    ClipboardSnapshot critSnap{};
    critSnap.riskLevel = RiskLevel::Critical;
    critSnap.riskScore = 95;

    // Safe -> always Allow
    CSG_EXPECT(engine.evaluatePaste(safeSnap, externalProc, store).decision == PolicyDecision::Allow);

    // Warning/Critical -> Trusted -> Allow
    CSG_EXPECT(engine.evaluatePaste(warnSnap, trustedProc, store).decision == PolicyDecision::Allow);
    CSG_EXPECT(engine.evaluatePaste(critSnap, trustedProc, store).decision == PolicyDecision::Allow);

    // Warning -> External -> Confirm
    CSG_EXPECT(engine.evaluatePaste(warnSnap, externalProc, store).decision == PolicyDecision::Confirm);

    // Critical -> External -> ConfirmProminent
    CSG_EXPECT(engine.evaluatePaste(critSnap, externalProc, store).decision == PolicyDecision::ConfirmProminent);

    // Critical -> Unknown (default external) -> ConfirmProminent
    CSG_EXPECT(engine.evaluatePaste(critSnap, unknownProc, store).decision == PolicyDecision::ConfirmProminent);

    // Degraded hook -> WarnMonitorOnly (never claims blocked!)
    CSG_EXPECT(engine.evaluatePaste(critSnap, externalProc, store, false).decision == PolicyDecision::WarnMonitorOnly);
}

void testSqliteDatabaseAndEventRepository() {
    using namespace csg;
    using namespace csg::policy;
    using namespace csg::storage;

    Database db;
    CSG_EXPECT(db.open(":memory:"));
    CSG_EXPECT(db.isOpen());
    CSG_EXPECT(db.schemaVersion() == constants::kDatabaseSchemaVersion);

    // 1. Settings round-trip
    AppSettings settings;
    settings.startWithWindows = true;
    settings.language = "vi";
    settings.approvalTtlMs = 30000;
    settings.retentionDays = 90;
    settings.ruleConfig.ruleEnabled["SECRET_JWT"] = false;
    settings.ruleConfig.criticalPatterns = {"10.1*", "SECRET-*"};
    settings.ruleConfig.warningPatterns = {"*.corp", "INTERNAL ONLY"};
    CSG_EXPECT(db.saveSettings(settings));

    const AppSettings loaded = db.loadSettings();
    CSG_EXPECT(loaded.startWithWindows == true);
    CSG_EXPECT(loaded.language == "vi");
    CSG_EXPECT(loaded.approvalTtlMs == 30000);
    CSG_EXPECT(loaded.retentionDays == 90);
    CSG_EXPECT(!loaded.storeRawClipboard);
    CSG_EXPECT(!loaded.ruleConfig.isRuleEnabled("SECRET_JWT"));
    CSG_EXPECT(loaded.ruleConfig.criticalPatterns.size() == 2);
    CSG_EXPECT(loaded.ruleConfig.warningPatterns.size() == 2);

    // 2. Trusted apps CRUD
    TrustedAppEntry app{};
    app.displayName = "Windows Terminal";
    app.executablePath = L"C:\\Windows\\System32\\wt.exe";
    app.normalizedPath = L"c:\\windows\\system32\\wt.exe";
    app.enabled = true;
    app.note = "Dev terminal";
    CSG_EXPECT(db.upsertTrustedApp(app));

    auto apps = db.loadTrustedApps();
    CSG_EXPECT(apps.size() == 1);
    CSG_EXPECT(apps[0].displayName == "Windows Terminal");
    CSG_EXPECT(apps[0].enabled);

    CSG_EXPECT(db.setTrustedAppEnabled(app.normalizedPath, false));
    apps = db.loadTrustedApps();
    CSG_EXPECT(apps.size() == 1 && !apps[0].enabled);

    CSG_EXPECT(db.removeTrustedApp(app.normalizedPath));
    CSG_EXPECT(db.loadTrustedApps().empty());

    // 3. Event repository + defensive redaction + today counts + clear
    EventRepository repo(db);
    SecurityEventRecord ev1{};
    ev1.eventType = "paste_attempt";
    ev1.riskLevel = "Critical";
    ev1.riskScore = 95;
    ev1.destinationName = "chrome.exe";
    ev1.destinationExecutable = "c:\\program files\\google\\chrome\\application\\chrome.exe";
    ev1.ruleIds = {"SECRET_PASSWORD_ASSIGNMENT"};
    ev1.decision = "cancelled";
    ev1.contentFingerprint = "deadbeef01234567";
    ev1.clipboardSequence = 101;
    // Deliberately pass unredacted secret to verify defensive redaction layer catches it!
    ev1.detailsRedacted = "Matched password=UltraSecretDoNotStore999";
    ev1.enforcementStatus = "CancelledByUser";
    CSG_EXPECT(repo.insertEvent(ev1));

    SecurityEventRecord ev2 = ev1;
    ev2.riskLevel = "Warning";
    ev2.riskScore = 42;
    ev2.ruleIds = {"INTERNAL_HOSTNAME"};
    ev2.detailsRedacted = "Matched build01.corp";
    CSG_EXPECT(repo.insertEvent(ev2));

    auto recent = repo.recentEvents(10);
    CSG_EXPECT(recent.size() == 2);
    CSG_EXPECT(recent[1].detailsRedacted.find("UltraSecretDoNotStore999") == std::string::npos);

    auto counts = repo.todayCounts();
    CSG_EXPECT(counts.criticalCount == 1);
    CSG_EXPECT(counts.warningCount == 1);

    CSG_EXPECT(repo.clearHistory());
    CSG_EXPECT(repo.recentEvents(10).empty());

    db.close();
    CSG_EXPECT(!db.isOpen());
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    testTrustedAppStore();
    testPolicyEngineMatrix();
    testSqliteDatabaseAndEventRepository();

    if (g_failures == 0) {
        std::cout << "[PASS] All Phase 3 policy and SQLite storage tests passed.\n";
        return 0;
    }

    std::cerr << "[FAIL] " << g_failures << " assertion(s) failed.\n";
    return 1;
}
