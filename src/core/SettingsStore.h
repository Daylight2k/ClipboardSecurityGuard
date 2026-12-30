#pragma once

#include "core/ContentGuardEngine.h"

#include <filesystem>
#include <string>
#include <vector>

namespace csg::core {

struct UserSettings {
    bool enabled = true;
    bool startWithWindows = false;
    std::string language = "vi"; // "vi", "en", "ko"
    bool detectSecrets = true;
    bool detectEmail = true;
    std::vector<std::string> customPatterns;

    [[nodiscard]] GuardConfig toGuardConfig() const {
        return GuardConfig{detectSecrets, detectEmail, customPatterns};
    }

    void validate() {
        if (language != "vi" && language != "en" && language != "ko") {
            language = "vi";
        }
    }
};

class SettingsStore {
public:
    [[nodiscard]] static std::filesystem::path defaultSettingsPath();
    [[nodiscard]] static UserSettings load(const std::filesystem::path& path = defaultSettingsPath());
    static bool save(const UserSettings& settings, const std::filesystem::path& path = defaultSettingsPath());
    static void applyWindowsAutoStart(bool enabled);
};

} // namespace csg::core
