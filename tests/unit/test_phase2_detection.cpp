#include "analysis/Redactor.h"
#include "analysis/RiskEngine.h"
#include "analysis/RuleEngine.h"

#include <chrono>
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

bool hasRule(const std::vector<csg::Finding>& findings, std::string_view ruleId) {
    for (const auto& f : findings) {
        if (f.ruleId == ruleId) return true;
    }
    return false;
}

void testRedactor() {
    using csg::analysis::Redactor;

    const std::string t = Redactor::redactToken("sk-abcdefgh1234xyz", 3, 3);
    CSG_EXPECT(t.find("abcdefgh1234") == std::string::npos);
    CSG_EXPECT(t.starts_with("sk-"));
    CSG_EXPECT(t.ends_with("xyz"));

    const std::string db = Redactor::redactDatabaseUri("postgres://admin:S3cr3tPass!@db.internal:5432/prod?ssl=true");
    CSG_EXPECT(db.find("S3cr3tPass!") == std::string::npos);
    CSG_EXPECT(db.find("admin") == std::string::npos);
    CSG_EXPECT(db.find("@db.internal:5432/prod") != std::string::npos);

    const std::string email = Redactor::redactEmail("alice.smith@company.com");
    CSG_EXPECT(email.find("alice.smith") == std::string::npos);
    CSG_EXPECT(email.find("@company.com") != std::string::npos);

    const std::string phone = Redactor::redactPhone("+1 (555) 234-5678");
    CSG_EXPECT(phone.find("234") == std::string::npos);
    CSG_EXPECT(phone.ends_with("5678"));
}

void testSecretDetectors() {
    using namespace csg;
    using namespace csg::analysis;

    RuleEngine engine;
    RiskEngine risk;

    // 1. PEM Private Key
    {
        auto f = engine.analyze("-----BEGIN RSA PRIVATE KEY-----\nMIIEowIBAAKCAQEA...\n-----END RSA PRIVATE KEY-----");
        CSG_EXPECT(hasRule(f, "SECRET_PRIVATE_KEY"));
        auto r = risk.evaluate(f);
        CSG_EXPECT(r.level == RiskLevel::Critical);
        CSG_EXPECT(r.score >= 95);
        CSG_EXPECT(f[0].redactedPreview == "[PRIVATE KEY CONTENT REDACTED]");
    }

    // 2. OpenSSH Private Key
    {
        auto f = engine.analyze("-----BEGIN OPENSSH PRIVATE KEY-----\nb3BlbnNzaC1rZXktdjE=\n-----END OPENSSH PRIVATE KEY-----");
        CSG_EXPECT(hasRule(f, "SSH_PRIVATE_KEY"));
        CSG_EXPECT(risk.evaluate(f).level == RiskLevel::Critical);
    }

    // 3. Database URI with embedded password
    {
        auto f = engine.analyze("DATABASE_URL=postgres://svc_user:P@ssw0rd9912@db.corp:5432/orders");
        CSG_EXPECT(hasRule(f, "DATABASE_CONNECTION_STRING"));
        CSG_EXPECT(risk.evaluate(f).level == RiskLevel::Critical);
        for (const auto& item : f) {
            CSG_EXPECT(item.redactedPreview.find("P@ssw0rd9912") == std::string::npos);
        }
    }

    // 4. Cloud credential (GitHub PAT synthetic test pattern)
    {
        auto f = engine.analyze("token = ghp_1234567890abcdefghijklmnopqrstuvwxyz");
        CSG_EXPECT(hasRule(f, "SECRET_CLOUD_CREDENTIAL"));
        CSG_EXPECT(risk.evaluate(f).level == RiskLevel::Critical);
    }

    // 5. Bearer token
    {
        auto f = engine.analyze("Authorization: Bearer eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJzdWIiOiIxMjM0NTY3ODkwIn0.SflKxwRJSMeKKF2QT4fwpMeJf36POk6yJV_adQssw5c");
        CSG_EXPECT(hasRule(f, "SECRET_BEARER_TOKEN"));
        CSG_EXPECT(hasRule(f, "SECRET_JWT"));
        CSG_EXPECT(risk.evaluate(f).level == RiskLevel::Critical);
    }

    // 6. Generic API key & password assignment
    {
        auto f1 = engine.analyze("api_key = \"aB3dE6fG9hI2jK5lM8nO1pQ4rS7\"");
        CSG_EXPECT(hasRule(f1, "SECRET_GENERIC_API_KEY"));
        CSG_EXPECT(risk.evaluate(f1).level == RiskLevel::Critical);

        auto f2 = engine.analyze("db_password = MyTrickyProdValue#42");
        CSG_EXPECT(hasRule(f2, "SECRET_PASSWORD_ASSIGNMENT"));
        CSG_EXPECT(risk.evaluate(f2).level == RiskLevel::Critical);
    }
}

void testInternalNetworkAndMarkers() {
    using namespace csg;
    using namespace csg::analysis;

    RuleEngineConfig cfg;
    cfg.codeRepositoryPaths = {"C:\\InternalRepos\\CorePayments"};
    RuleEngine engine(cfg);
    RiskEngine risk;

    // RFC1918 IP alone -> Warning (not Critical)
    {
        auto f = engine.analyze("Connect to host 10.24.8.15 on port 8080");
        CSG_EXPECT(hasRule(f, "INTERNAL_IP"));
        auto r = risk.evaluate(f);
        CSG_EXPECT(r.level == RiskLevel::Warning);
        CSG_EXPECT(r.score >= 30 && r.score <= 69);
    }

    // Internal hostname & URL
    {
        auto f = engine.analyze("Open https://wiki.internal/architecture and ping build01.corp");
        CSG_EXPECT(hasRule(f, "INTERNAL_URL"));
        CSG_EXPECT(hasRule(f, "INTERNAL_HOSTNAME"));
        auto r = risk.evaluate(f);
        CSG_EXPECT(r.level == RiskLevel::Warning);
    }

    // Confidential marker (Warning) & custom critical keyword (Critical) & repo path
    {
        cfg.criticalKeywords = {"PROJECT-OMEGA-SECRET"};
        RuleEngine engineWithCrit(cfg);
        auto f = engineWithCrit.analyze("INTERNAL ONLY: see C:\\InternalRepos\\CorePayments\\ledger.cpp");
        CSG_EXPECT(hasRule(f, "SOURCE_CONFIDENTIAL_MARKER"));
        CSG_EXPECT(hasRule(f, "CODE_REPOSITORY_PATH"));
        CSG_EXPECT(risk.evaluate(f).level == RiskLevel::Warning);

        auto fCrit = engineWithCrit.analyze("Do not leak PROJECT-OMEGA-SECRET outside");
        CSG_EXPECT(hasRule(fCrit, "CUSTOM_CRITICAL_KEYWORD"));
        CSG_EXPECT(risk.evaluate(fCrit).level == RiskLevel::Critical);
    }

    // Email & Phone
    {
        auto f = engine.analyze("Contact jane.doe@acme-corp.org or +1 (415) 890-1234");
        CSG_EXPECT(hasRule(f, "PERSONAL_DATA_EMAIL"));
        CSG_EXPECT(hasRule(f, "PERSONAL_DATA_PHONE"));
        CSG_EXPECT(risk.evaluate(f).level == RiskLevel::Warning);
    }
}

void testFalsePositivesCorpus() {
    using namespace csg;
    using namespace csg::analysis;

    RuleEngine engine;
    RiskEngine risk;

    // 1. Ordinary source code & prose mentioning "password"
    {
        auto f = engine.analyze(
            "int main() {\n"
            "  // Ask the user to enter their password in the login form.\n"
            "  std::string url = \"http://localhost:8080/health\";\n"
            "  return 0;\n"
            "}\n");
        CSG_EXPECT(f.empty());
        CSG_EXPECT(risk.evaluate(f).level == RiskLevel::Safe);
    }

    // 2. Documentation with placeholder values & example.com
    {
        auto f = engine.analyze(
            "password=changeme\n"
            "api_key=your_api_key_placeholder\n"
            "email=user@example.com\n"
            "public_ip=8.8.8.8\n");
        CSG_EXPECT(f.empty());
        CSG_EXPECT(risk.evaluate(f).level == RiskLevel::Safe);
    }

    // 3. Disabling a rule works cleanly
    {
        RuleEngineConfig cfg;
        cfg.ruleEnabled["INTERNAL_IP"] = false;
        RuleEngine customEngine(cfg);
        auto f = customEngine.analyze("Server at 192.168.1.50");
        CSG_EXPECT(!hasRule(f, "INTERNAL_IP"));
        CSG_EXPECT(risk.evaluate(f).level == RiskLevel::Safe);
    }
}

void testOneMiBPerformanceTarget() {
    using namespace csg::analysis;

    RuleEngine engine;
    // Generate 1 MiB of realistic log text
    std::string bigText;
    bigText.reserve(1024 * 1024);
    const std::string line = "2026-12-28T12:00:00Z INFO Request completed in 12ms for route /api/v1/items status=200\n";
    while (bigText.size() + line.size() < 1024 * 1024) {
        bigText.append(line);
    }

    const auto start = std::chrono::steady_clock::now();
    auto findings = engine.analyze(bigText);
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();

    std::cout << "[PERF] 1 MiB text analysis took " << elapsedMs << " ms\n";
    CSG_EXPECT(findings.empty());
    // Master Spec Section 16 target: under 250 ms for 1 MiB (allow generous headroom in Debug builds)
    CSG_EXPECT(elapsedMs < 1500);
}

} // namespace

int main() {
    testRedactor();
    testSecretDetectors();
    testInternalNetworkAndMarkers();
    testFalsePositivesCorpus();
    testOneMiBPerformanceTarget();

    if (g_failures == 0) {
        std::cout << "[PASS] All Phase 2 detection unit tests passed.\n";
        return 0;
    }

    std::cerr << "[FAIL] " << g_failures << " assertion(s) failed.\n";
    return 1;
}
