#pragma once

#include <QIcon>
#include <QString>

#include <string>
#include <string_view>

namespace csg::ui {

enum class AppLanguage {
    English = 0,
    Vietnamese = 1,
    Korean = 2
};

class I18n {
public:
    static void setLanguage(AppLanguage lang) noexcept;
    static void setLanguageCode(std::string_view code) noexcept;
    [[nodiscard]] static AppLanguage currentLanguage() noexcept;
    [[nodiscard]] static std::string currentLanguageCode();

    [[nodiscard]] static QString tr(const char* key);
    [[nodiscard]] static QString trKey(std::string_view key, std::string_view fallback = {});
    [[nodiscard]] static QIcon createAppIcon();
    [[nodiscard]] static QIcon createTrayIcon(bool enabled);
};

} // namespace csg::ui
