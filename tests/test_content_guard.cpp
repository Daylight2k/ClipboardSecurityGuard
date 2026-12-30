#include "core/ContentGuardEngine.h"
#include "core/CopyGuardController.h"
#include "core/SettingsStore.h"

#include <QCoreApplication>

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

int g_failures = 0;

void expect(bool cond, const char* expr, int line) {
    if (!cond) {
        std::cerr << "[FAIL] Line " << line << ": " << expr << "\n";
        ++g_failures;
    }
}

#define CSG_EXPECT(cond) expect((cond), #cond, __LINE__)

void testSecretsMasking() {
    using namespace csg::core;

    GuardConfig cfg;
    cfg.detectSecrets = true;
    cfg.detectEmail = false;
    ContentGuardEngine engine(cfg);

    // Password assignment keeps key name and masks only value
    {
        auto r = engine.analyzeAndMask("login password=SuperSecret9988 done");
        CSG_EXPECT(r.detected);
        CSG_EXPECT(r.secretCount == 1);
        CSG_EXPECT(r.maskedText == "login password=*** done");
    }

    // DB URI masks only embedded password
    {
        auto r = engine.analyzeAndMask("url=postgres://admin:TopSecret42@db.internal:5432/app");
        CSG_EXPECT(r.detected);
        CSG_EXPECT(r.maskedText == "url=postgres://admin:***@db.internal:5432/app");
    }

    // Bearer token masks token value
    {
        auto r = engine.analyzeAndMask("Authorization: Bearer abcdef1234567890XYZ987654");
        CSG_EXPECT(r.detected);
        CSG_EXPECT(r.maskedText == "Authorization: Bearer ***");
    }

    // OpenSSH private key block masked completely
    {
        auto r = engine.analyzeAndMask(
            "key:\n-----BEGIN OPENSSH PRIVATE KEY-----\nAAAAB3NzaC1yc2EAAAADAQAB\n-----END OPENSSH PRIVATE KEY-----\nend");
        CSG_EXPECT(r.detected);
        CSG_EXPECT(r.maskedText == "key:\n***\nend");
    }

    // Placeholders ignored
    {
        auto r = engine.analyzeAndMask("password=changeme api_key=your_api_key_placeholder");
        CSG_EXPECT(!r.detected);
    }
}

void testEmailAndCustomPatternsMasking() {
    using namespace csg::core;

    GuardConfig cfg;
    cfg.detectSecrets = true;
    cfg.detectEmail = true;
    cfg.customPatterns = {
        "10.1*",
        "192.168.50.*",
        "172.16.0.0/12",
        "SECRET-*",
        "*.corp",
        "INTERNAL ONLY"
    };
    ContentGuardEngine engine(cfg);

    {
        auto r = engine.analyzeAndMask(
            "Host 10.15.8.20 & 192.168.50.7 & 172.20.1.9, mail alice@acme.org, tag SECRET-ALPHA9, server web01.corp, INTERNAL ONLY");
        CSG_EXPECT(r.detected);
        CSG_EXPECT(r.emailCount == 1);
        CSG_EXPECT(r.customCount == 6);
        CSG_EXPECT(r.maskedText ==
            "Host *** & *** & ***, mail ***, tag ***, server ***, ***");
    }

    // Non-matching IPs and example.com stay untouched
    {
        auto r = engine.analyzeAndMask("Public 8.8.8.8 and user@example.com are fine");
        CSG_EXPECT(!r.detected);
    }

    // Turning off detectSecrets & detectEmail leaves only custom patterns
    {
        GuardConfig onlyCustom;
        onlyCustom.detectSecrets = false;
        onlyCustom.detectEmail = false;
        onlyCustom.customPatterns = {"my-key"};
        ContentGuardEngine customOnly(onlyCustom);

        auto r1 = customOnly.analyzeAndMask("password=RealSecret12345 mail alice@acme.org");
        CSG_EXPECT(!r1.detected);

        auto r2 = customOnly.analyzeAndMask("use my-key here");
        CSG_EXPECT(r2.detected && r2.customCount == 1 && r2.maskedText == "use *** here");
    }

    // Partial masking mode: API key, Email, IPv4, short password, private key, and Vietnamese UTF-8 keyword
    {
        GuardConfig pCfg;
        pCfg.detectSecrets = true;
        pCfg.detectEmail = true;
        pCfg.partialMask = true;
        pCfg.customPatterns = {"192.168.1.*", "dự-án-mật-2026"};
        ContentGuardEngine pEngine(pCfg);

        auto r1 = pEngine.analyzeAndMask("API_KEY=sk-proj-abc9876543211234");
        CSG_EXPECT(r1.detected && r1.maskedText == "API_KEY=sk-****1234");

        auto r2 = pEngine.analyzeAndMask("Mail cuong.le@company.vn IP 192.168.1.50");
        CSG_EXPECT(r2.detected && r2.maskedText == "Mail cu****@c****.vn IP 192.***.***.50");

        auto r3 = pEngine.analyzeAndMask("password=abc123");
        CSG_EXPECT(r3.detected && r3.maskedText == "password=a****3");

        auto r4 = pEngine.analyzeAndMask("-----BEGIN OPENSSH PRIVATE KEY-----\nAAAAB3Nza\n-----END OPENSSH PRIVATE KEY-----");
        CSG_EXPECT(r4.detected && r4.maskedText == "***");

        auto r5 = pEngine.analyzeAndMask("Tag dự-án-mật-2026 ok");
        CSG_EXPECT(r5.detected && r5.maskedText == "Tag dự-****2026 ok");
    }
}

void testSettingsAndController() {
    using namespace csg;
    using namespace csg::core;

    const auto tmpPath = std::filesystem::temp_directory_path() / L"csg_v1_test_settings.json";
    std::error_code ec;
    std::filesystem::remove(tmpPath, ec);

    UserSettings s;
    s.enabled = true;
    s.startWithWindows = false;
    s.darkMode = true;
    s.detectSecrets = true;
    s.detectEmail = true;
    s.customPatterns = {"10.1*", "SECRET-*"};
    CSG_EXPECT(SettingsStore::save(s, tmpPath));

    const UserSettings loaded = SettingsStore::load(tmpPath);
    CSG_EXPECT(loaded.enabled == true);
    CSG_EXPECT(loaded.darkMode == true);
    CSG_EXPECT(loaded.detectSecrets == true);
    CSG_EXPECT(loaded.detectEmail == true);
    CSG_EXPECT(loaded.customPatterns.size() == 2);

    CopyGuardController ctrl(tmpPath);
    ctrl.initialize(false); // Test mode (no system clipboard side effects)

    int alertCalls = 0;
    int dismissCalls = 0;
    std::uint64_t lastAlertId = 0;
    int lastSec = 0, lastMail = 0, lastCust = 0;
    QStringList lastSecItems, lastMailItems, lastCustItems;
    QObject::connect(
        &ctrl,
        &CopyGuardController::alertTriggered,
        [&](std::uint64_t id, int sec, int mail, int cust, const QStringList& sItems, const QStringList& mItems, const QStringList& cItems) {
            ++alertCalls;
            lastAlertId = id;
            lastSec = sec;
            lastMail = mail;
            lastCust = cust;
            lastSecItems = sItems;
            lastMailItems = mItems;
            lastCustItems = cItems;
        });
    QObject::connect(&ctrl, &CopyGuardController::alertDismissed, [&]() {
        ++dismissCalls;
    });

    // 1. Copy sensitive text -> immediately quarantined before confirmation -> choose Mask with ***
    ClipboardCapture c1{};
    c1.sequenceNumber = 10;
    c1.status = ClipboardReadStatus::Ok;
    c1.utf8Text = "Server 10.15.2.3 password=MySecretValue99";
    ctrl.simulateClipboardCaptureForTest(std::move(c1));
    CSG_EXPECT(alertCalls == 1);
    CSG_EXPECT(ctrl.clipboardWasQuarantinedForTest());
    CSG_EXPECT(lastSec == 1 && lastMail == 0 && lastCust == 1);
    CSG_EXPECT(lastSecItems.size() == 1 && lastSecItems[0] == "MySecretValue99");
    CSG_EXPECT(lastCustItems.size() == 1 && lastCustItems[0] == "10.15.2.3");

    ctrl.resolveAlert(lastAlertId, true);
    CSG_EXPECT(ctrl.lastWrittenTextForTest() == "Server *** password=***");

    // 2. Copy sensitive text -> choose Keep Original -> restored & does not re-prompt
    ClipboardCapture c2{};
    c2.sequenceNumber = 11;
    c2.status = ClipboardReadStatus::Ok;
    c2.utf8Text = "Contact bob@company.com";
    ctrl.simulateClipboardCaptureForTest(std::move(c2));
    CSG_EXPECT(alertCalls == 2);
    ctrl.resolveAlert(lastAlertId, false);
    CSG_EXPECT(ctrl.clipboardWasRestoredForTest());
    CSG_EXPECT(ctrl.lastWrittenTextForTest() == "Contact bob@company.com");

    ClipboardCapture c2Repeat{};
    c2Repeat.sequenceNumber = 12;
    c2Repeat.status = ClipboardReadStatus::Ok;
    c2Repeat.utf8Text = "Contact bob@company.com";
    ctrl.simulateClipboardCaptureForTest(std::move(c2Repeat));
    CSG_EXPECT(alertCalls == 2); // No infinite re-prompt!

    // 2b. Copy Excel-style table with CF_HTML (colored cells) -> Mask preserves colors & updates CF_HTML offsets
    ClipboardCapture cExcel{};
    cExcel.sequenceNumber = 14;
    cExcel.status = ClipboardReadStatus::Ok;
    cExcel.utf8Text = "Server\t10.15.2.3\r\nEmail\talice@corp.org";
    cExcel.htmlFormatRaw =
        "Version:0.9\r\n"
        "StartHTML:0000000105\r\n"
        "EndHTML:0000000399\r\n"
        "StartFragment:0000000145\r\n"
        "EndFragment:0000000360\r\n"
        "<html><head><style>.xl65{background:#ffeb9c;color:#9c0006;}</style></head>"
        "<body><table><!--StartFragment-->"
        "<tr><td class=\"xl65\" style=\"background:#ffeb9c\">Server</td><td class=\"xl65\">10.15.2.3</td></tr>"
        "<tr><td>Email</td><td>alice@corp.org</td></tr>"
        "<!--EndFragment--></table></body></html>";
    ctrl.simulateClipboardCaptureForTest(std::move(cExcel));
    CSG_EXPECT(alertCalls == 3);
    ctrl.resolveAlert(lastAlertId, true);
    CSG_EXPECT(ctrl.clipboardWasRestoredForTest());
    CSG_EXPECT(ctrl.lastWrittenTextForTest() == "Server\t***\r\nEmail\t***");
    const std::string& maskedHtml = ctrl.lastWrittenHtmlForTest();
    CSG_EXPECT(maskedHtml.find("background:#ffeb9c") != std::string::npos);
    CSG_EXPECT(maskedHtml.find("<td class=\"xl65\">***</td>") != std::string::npos);
    CSG_EXPECT(maskedHtml.find("<td>***</td>") != std::string::npos);
    CSG_EXPECT(maskedHtml.find("10.15.2.3") == std::string::npos);
    CSG_EXPECT(maskedHtml.find("alice@corp.org") == std::string::npos);
    char expectedEnd[32] = {};
    std::snprintf(expectedEnd, sizeof(expectedEnd), "EndHTML:%010zu", maskedHtml.size());
    CSG_EXPECT(maskedHtml.find(expectedEnd) != std::string::npos);

    // 2c. Regression: Copying ANOTHER sensitive text while alert is still open must supersede & update alert!
    ClipboardCapture cFirst{};
    cFirst.sequenceNumber = 15;
    cFirst.status = ClipboardReadStatus::Ok;
    cFirst.utf8Text = "First old@corp.org";
    ctrl.simulateClipboardCaptureForTest(std::move(cFirst));
    CSG_EXPECT(alertCalls == 4);
    const std::uint64_t staleId = lastAlertId;

    ClipboardCapture cSecond{};
    cSecond.sequenceNumber = 16;
    cSecond.status = ClipboardReadStatus::Ok;
    cSecond.utf8Text = "Second newer@corp.org";
    ctrl.simulateClipboardCaptureForTest(std::move(cSecond));
    CSG_EXPECT(alertCalls == 5);
    CSG_EXPECT(lastAlertId != staleId);
    CSG_EXPECT(lastMailItems.size() == 1 && lastMailItems[0] == "newer@corp.org");

    // Stale alert resolving must be ignored; resolving latest alert writes newer masked text.
    ctrl.resolveAlert(staleId, false);
    CSG_EXPECT(ctrl.isAlertOpen());
    ctrl.resolveAlert(lastAlertId, true);
    CSG_EXPECT(!ctrl.isAlertOpen());
    CSG_EXPECT(ctrl.lastWrittenTextForTest() == "Second ***");

    // 2d. Regression: Copying SAFE text while alert is open must dismiss stale alert automatically!
    ClipboardCapture cOpen{};
    cOpen.sequenceNumber = 17;
    cOpen.status = ClipboardReadStatus::Ok;
    cOpen.utf8Text = "Temp secret@corp.org";
    ctrl.simulateClipboardCaptureForTest(std::move(cOpen));
    CSG_EXPECT(alertCalls == 6 && ctrl.isAlertOpen());

    ClipboardCapture cSafe{};
    cSafe.sequenceNumber = 18;
    cSafe.status = ClipboardReadStatus::Ok;
    cSafe.utf8Text = "Totally harmless plain note";
    ctrl.simulateClipboardCaptureForTest(std::move(cSafe));
    CSG_EXPECT(dismissCalls == 1 && !ctrl.isAlertOpen());

    // 3. Turn OFF -> no alerts
    ctrl.setEnabled(false);
    ClipboardCapture c3{};
    c3.sequenceNumber = 19;
    c3.status = ClipboardReadStatus::Ok;
    c3.utf8Text = "password=AnotherSecret1234";
    ctrl.simulateClipboardCaptureForTest(std::move(c3));
    CSG_EXPECT(alertCalls == 6);

    std::filesystem::remove(tmpPath, ec);
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    testSecretsMasking();
    testEmailAndCustomPatternsMasking();
    testSettingsAndController();

    if (g_failures == 0) {
        std::cout << "[PASS] All ContentGuard & CopyGuardController tests passed.\n";
        return 0;
    }
    std::cerr << "[FAIL] " << g_failures << " assertion(s) failed.\n";
    return 1;
}
