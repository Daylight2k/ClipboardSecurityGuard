#include "ui/I18n.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include <atomic>
#include <unordered_map>

namespace csg::ui {

namespace {

std::atomic<int> g_lang{static_cast<int>(AppLanguage::Vietnamese)};

struct LocalizedEntry {
    const char* en;
    const char* vi;
    const char* ko;
};

const std::unordered_map<std::string_view, LocalizedEntry>& table() {
    static const std::unordered_map<std::string_view, LocalizedEntry> kTable = {
        {"app.title", {"Clipboard Security Guard", "Clipboard Security Guard", "Clipboard Security Guard"}},

        // Main window (compact UniKey layout)
        {"main.status_on", {"Protection ON", "Đang bật", "보호 켜짐"}},
        {"main.status_off", {"Protection OFF", "Đang tắt", "보호 꺼짐"}},
        {"main.auto_start", {"Start with Windows", "Mở cùng Windows", "Windows 시작 시 실행"}},
        {"main.rules_title", {"Auto Detect", "Tự động phát hiện", "자동 감지"}},
        {"main.rule_secrets", {"Passwords && Secret Keys", "Khóa bí mật && Mật khẩu", "비밀번호 및 비밀 키"}},
        {"main.rule_email", {"Email Addresses", "Địa chỉ Email", "이메일 주소"}},
        {"main.keywords_title", {"Protected Keywords", "Từ khóa cần bảo vệ", "보호할 키워드"}},
        {"main.keywords_hint", {
            "One per line (supports * and CIDR)\nExample:\n10.1*\n192.168.1.*\n10.0.0.0/8\nSECRET-*",
            "Mỗi dòng 1 mục (hỗ trợ * và CIDR)\nVí dụ:\n10.1*\n192.168.1.*\n10.0.0.0/8\nma-noi-bo*",
            "줄당 하나 입력 (* 및 CIDR 지원)\n예:\n10.1*\n192.168.1.*\n10.0.0.0/8\nSECRET-*"}},

        // Red Alert Dialog (compact: GIF + Title + Findings + Question + 2 buttons)
        {"alert.window_title", {"Security Warning", "Cảnh báo bảo mật", "보안 경고"}},
        {"alert.headline", {
            "Sensitive information detected!",
            "Phát hiện thông tin nhạy cảm!",
            "민감한 정보가 감지되었습니다!"}},
        {"alert.question", {
            "Do you want to replace this content with ***?",
            "Bạn có muốn thay nội dung này bằng *** không?",
            "이 내용을 ***로 바꾸시겠습니까?"}},
        {"alert.item_secret", {"Secret key / Password (%1)", "Khóa bí mật / Mật khẩu (%1)", "비밀 키 / 비밀번호 (%1)"}},
        {"alert.item_email", {"Email address (%1)", "Địa chỉ Email (%1)", "이메일 주소 (%1)"}},
        {"alert.item_custom", {"Protected keyword (%1)", "Từ khóa cần bảo vệ (%1)", "보호 키워드 (%1)"}},
        {"alert.btn_keep", {"Keep Original", "Giữ nguyên", "원본 유지"}},
        {"alert.btn_mask", {"Hide It", "Ẩn đi", "숨기기"}},

        // Tray icon & menu
        {"tray.open", {"Open Clipboard Guard", "Mở Clipboard Guard", "Clipboard Guard 열기"}},
        {"tray.turn_on", {"Turn ON Protection", "Bật bảo vệ", "보호 켜기"}},
        {"tray.turn_off", {"Turn OFF Protection", "Tắt bảo vệ", "보호 끄기"}},
        {"tray.exit", {"Exit", "Thoát", "종료"}},
        {"tray.tooltip_on", {
            "Clipboard Guard — ON\nClick: Turn OFF • Double-click: Open",
            "Clipboard Guard — Đang bật\nClick: Tắt nhanh • Double-click: Mở ứng dụng",
            "Clipboard Guard — 켜짐\n클릭: 끄기 • 더블클릭: 열기"}},
        {"tray.tooltip_off", {
            "Clipboard Guard — OFF\nClick: Turn ON • Double-click: Open",
            "Clipboard Guard — Đang tắt\nClick: Bật nhanh • Double-click: Mở ứng dụng",
            "Clipboard Guard — 꺼짐\n클릭: 켜기 • 더블클릭: 열기"}}
    };
    return kTable;
}

QPixmap renderAppPixmap(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = static_cast<qreal>(size);

    QPainterPath shield;
    shield.moveTo(s * 0.50, s * 0.06);
    shield.lineTo(s * 0.89, s * 0.19);
    shield.lineTo(s * 0.84, s * 0.58);
    shield.quadTo(s * 0.78, s * 0.82, s * 0.50, s * 0.94);
    shield.quadTo(s * 0.22, s * 0.82, s * 0.16, s * 0.58);
    shield.lineTo(s * 0.11, s * 0.19);
    shield.closeSubpath();

    QLinearGradient grad(0, s * 0.06, 0, s * 0.94);
    grad.setColorAt(0.0, QColor("#22c55e"));
    grad.setColorAt(1.0, QColor("#15803d"));

    p.setPen(QPen(QColor("#dcfce7"), std::max(1.5, s * 0.045)));
    p.setBrush(grad);
    p.drawPath(shield);

    p.setPen(QPen(Qt::white, std::max(2.0, s * 0.08), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(s * 0.34, s * 0.52), QPointF(s * 0.45, s * 0.63));
    p.drawLine(QPointF(s * 0.45, s * 0.63), QPointF(s * 0.67, s * 0.39));

    return pix;
}

} // namespace

void I18n::setLanguage(AppLanguage lang) noexcept {
    g_lang.store(static_cast<int>(lang), std::memory_order_release);
}

void I18n::setLanguageCode(std::string_view code) noexcept {
    if (code == "vi") {
        setLanguage(AppLanguage::Vietnamese);
    } else if (code == "ko") {
        setLanguage(AppLanguage::Korean);
    } else {
        setLanguage(AppLanguage::English);
    }
}

AppLanguage I18n::currentLanguage() noexcept {
    return static_cast<AppLanguage>(g_lang.load(std::memory_order_acquire));
}

std::string I18n::currentLanguageCode() {
    switch (currentLanguage()) {
        case AppLanguage::Vietnamese: return "vi";
        case AppLanguage::Korean:     return "ko";
        case AppLanguage::English:    return "en";
    }
    return "vi";
}

QString I18n::tr(const char* key) {
    return trKey(key, key);
}

QString I18n::trKey(std::string_view key, std::string_view fallback) {
    const auto& t = table();
    const auto it = t.find(key);
    if (it == t.end()) {
        return QString::fromUtf8(fallback.data(), static_cast<qsizetype>(fallback.size()));
    }
    switch (currentLanguage()) {
        case AppLanguage::Vietnamese: return QString::fromUtf8(it->second.vi);
        case AppLanguage::Korean:     return QString::fromUtf8(it->second.ko);
        case AppLanguage::English:    return QString::fromUtf8(it->second.en);
    }
    return QString::fromUtf8(it->second.en);
}

namespace {

QIcon loadIconFromDisk(const QString& fileName) {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath("icons/" + fileName),
        QDir(appDir).filePath("resources/icons/" + fileName),
        QDir(appDir).filePath("../resources/icons/" + fileName),
        QDir(appDir).filePath("../../resources/icons/" + fileName)
    };
    for (const QString& path : candidates) {
        if (QFileInfo::exists(path)) {
            QPixmap base(path);
            if (!base.isNull()) {
                QIcon icon;
                for (int sz : {16, 20, 24, 32, 40, 48, 64, 128, 256}) {
                    icon.addPixmap(base.scaled(sz, sz, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                }
                return icon;
            }
        }
    }
    return {};
}

} // namespace

QIcon I18n::createAppIcon() {
    QIcon icon = loadIconFromDisk("app_logo.png");
    if (!icon.isNull()) {
        return icon;
    }
    for (int sz : {16, 32, 48, 64, 128}) {
        icon.addPixmap(renderAppPixmap(sz));
    }
    return icon;
}

QIcon I18n::createTrayIcon(bool enabled) {
    QIcon icon = loadIconFromDisk(enabled ? "app_on.png" : "app_off.png");
    if (!icon.isNull()) {
        return icon;
    }
    return createAppIcon();
}

} // namespace csg::ui
