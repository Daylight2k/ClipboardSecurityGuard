#pragma once

#include <QIcon>
#include <QString>

#include <string_view>

namespace csg::ui {

class I18n {
public:
    [[nodiscard]] static QString tr(const char* key);
    [[nodiscard]] static QString trKey(std::string_view key, std::string_view fallback);

    [[nodiscard]] static QIcon createAppIcon();
    [[nodiscard]] static QIcon createTrayIcon(bool enabled);
};

} // namespace csg::ui
