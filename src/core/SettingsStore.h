#pragma once

#include "core/ContentGuardEngine.h"

#include <filesystem>
#include <string>
#include <vector>

namespace csg::core {

struct UserSettings {
    bool enabled = true;
    bool startWithWindows = false;
    bool darkMode = false;
    bool partialMask = false;
    bool detectSecrets = true;
    bool detectEmail = true;
    std::vector<std::string> customPatterns;

    [[nodiscard]] GuardConfig toGuardConfig() const {
        return GuardConfig{detectSecrets, detectEmail, partialMask, customPatterns};
    }

    void validate() {}
};

class SettingsStore {
public:
    [[nodiscard]] static std::filesystem::path defaultSettingsPath();
    [[nodiscard]] static UserSettings load(const std::filesystem::path& path = defaultSettingsPath());
    static bool save(const UserSettings& settings, const std::filesystem::path& path = defaultSettingsPath());
    static void applyWindowsAutoStart(bool enabled);
};

} // namespace csg::core
