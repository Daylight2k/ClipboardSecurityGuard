#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace csg::core {

struct GuardConfig {
    bool detectSecrets = true;
    bool detectEmail = true;
    bool partialMask = false;
    std::vector<std::string> customPatterns;
};

enum class DetectionCategory {
    Secret,
    Email,
    CustomPattern
};

struct MatchSpan {
    std::size_t start = 0;
    std::size_t end = 0;
    DetectionCategory category = DetectionCategory::Secret;
};

struct GuardResult {
    bool detected = false;
    int secretCount = 0;
    int emailCount = 0;
    int customCount = 0;
    std::vector<std::string> secretItems;
    std::vector<std::string> emailItems;
    std::vector<std::string> customItems;
    std::string maskedText;
};

class ContentGuardEngine {
public:
    ContentGuardEngine() = default;
    explicit ContentGuardEngine(GuardConfig config);

    void setConfig(GuardConfig config);
    [[nodiscard]] const GuardConfig& config() const noexcept { return config_; }

    [[nodiscard]] GuardResult analyzeAndMask(std::string_view utf8Text) const;

    // Masks sensitive visible text inside a Windows CF_HTML clipboard payload
    // while preserving all HTML tags, CSS styles, Excel cell colors/borders, and
    // recalculating the CF_HTML byte-offset header.
    [[nodiscard]] std::string maskCfHtml(std::string_view cfHtmlRaw) const;

    static void secureErase(std::string& s) noexcept;

private:
    GuardConfig config_;
};

} // namespace csg::core
