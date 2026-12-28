#pragma once

#include <string>
#include <string_view>

namespace csg::analysis {

class Redactor {
public:
    // Example: "sk-abcdefgh1234xyz" -> "sk-••••••••xyz"
    [[nodiscard]] static std::string redactToken(std::string_view token, std::size_t keepPrefix = 3, std::size_t keepSuffix = 3);

    // Example: "password=supersecret" -> "password=••••••••"
    [[nodiscard]] static std::string redactAssignment(std::string_view key, std::string_view separator);

    // Example: "postgres://user:pass@db.internal:5432/app" -> "postgres://[REDACTED]@db.internal:5432/app"
    [[nodiscard]] static std::string redactDatabaseUri(std::string_view uri);

    // Example: "alice.smith@company.com" -> "al••••@company.com"
    [[nodiscard]] static std::string redactEmail(std::string_view email);

    // Example: "+1-555-234-5678" -> "••••••••5678"
    [[nodiscard]] static std::string redactPhone(std::string_view phone);

    [[nodiscard]] static std::string redactPrivateKey();
};

} // namespace csg::analysis
