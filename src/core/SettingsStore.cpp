#include "core/SettingsStore.h"

#include <Windows.h>
#include <ShlObj.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QString>

namespace csg::core {

namespace {

constexpr const char* kAppRegistryName = "ClipboardSecurityGuard";

} // namespace

std::filesystem::path SettingsStore::defaultSettingsPath() {
    PWSTR localAppData = nullptr;
    std::filesystem::path base;
    if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)) && localAppData) {
        base = std::filesystem::path(localAppData) / L"ClipboardSecurityGuard";
        ::CoTaskMemFree(localAppData);
    } else {
        base = std::filesystem::temp_directory_path() / L"ClipboardSecurityGuard";
    }
    return base / L"settings.json";
}

UserSettings SettingsStore::load(const std::filesystem::path& path) {
    UserSettings s;
    QFile f(QString::fromStdWString(path.wstring()));
    if (!f.open(QIODevice::ReadOnly)) {
        s.validate();
        return s;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        s.validate();
        return s;
    }
    const QJsonObject obj = doc.object();
    s.enabled = obj.value("enabled").toBool(s.enabled);
    s.startWithWindows = obj.value("start_with_windows").toBool(s.startWithWindows);
    s.darkMode = obj.value("dark_mode").toBool(s.darkMode);
    s.partialMask = obj.value("partial_mask").toBool(s.partialMask);
    s.detectSecrets = obj.value("detect_secrets").toBool(s.detectSecrets);
    s.detectEmail = obj.value("detect_email").toBool(s.detectEmail);

    if (obj.contains("custom_patterns") && obj.value("custom_patterns").isArray()) {
        s.customPatterns.clear();
        for (const auto& v : obj.value("custom_patterns").toArray()) {
            const std::string item = v.toString().trimmed().toStdString();
            if (!item.empty()) {
                s.customPatterns.push_back(item);
            }
        }
    }
    s.validate();
    return s;
}

bool SettingsStore::save(const UserSettings& raw, const std::filesystem::path& path) {
    UserSettings s = raw;
    s.validate();

    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);

    QJsonObject obj;
    obj["enabled"] = s.enabled;
    obj["start_with_windows"] = s.startWithWindows;
    obj["dark_mode"] = s.darkMode;
    obj["partial_mask"] = s.partialMask;
    obj["detect_secrets"] = s.detectSecrets;
    obj["detect_email"] = s.detectEmail;

    QJsonArray arr;
    for (const auto& p : s.customPatterns) {
        if (!p.empty()) {
            arr.append(QString::fromStdString(p));
        }
    }
    obj["custom_patterns"] = arr;

    QFile f(QString::fromStdWString(path.wstring()));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    return f.write(data) == data.size();
}

void SettingsStore::applyWindowsAutoStart(bool enabled) {
    QSettings runKey(
        "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",
        QSettings::NativeFormat);
    const QString appKey = QString::fromLatin1(kAppRegistryName);
    if (enabled) {
        wchar_t exePath[MAX_PATH] = {};
        if (::GetModuleFileNameW(nullptr, exePath, MAX_PATH) > 0) {
            runKey.setValue(appKey, QString("\"%1\" --minimized").arg(QString::fromWCharArray(exePath)));
        }
    } else {
        runKey.remove(appKey);
    }
}

} // namespace csg::core
