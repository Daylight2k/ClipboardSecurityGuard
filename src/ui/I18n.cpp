#include "ui/I18n.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include <unordered_map>

namespace csg::ui {

namespace {

const std::unordered_map<std::string_view, const char*>& table() {
    static const std::unordered_map<std::string_view, const char*> kTable = {
        {"app.title", "Clipboard Security Guard"},

        // Main window (compact UniKey layout, Vietnamese only)
        {"main.status_on", "Đang bật"},
        {"main.status_off", "Đang tắt"},
        {"main.auto_start", "Mở cùng Windows"},
        {"main.mask_full", "Che toàn bộ"},
        {"main.mask_partial", "Che 1 phần"},
        {"main.theme_light", "Sáng"},
        {"main.theme_dark", "Tối"},
        {"main.rules_title", "Tự động phát hiện"},
        {"main.rule_secrets", "Khóa bí mật && Mật khẩu"},
        {"main.rule_email", "Địa chỉ Email"},
        {"main.keywords_title", "Từ khóa cần bảo vệ"},
        {"main.keywords_hint",
         "Mỗi dòng 1 mục (hỗ trợ * và CIDR)\nVí dụ:\n10.1*\n192.168.1.*\n10.0.0.0/8\nma-noi-bo*"},

        // Red Alert Dialog
        {"alert.window_title", "Cảnh báo bảo mật"},
        {"alert.headline", "Phát hiện thông tin nhạy cảm!"},
        {"alert.subtitle", "Clipboard chứa %1 thông tin cần kiểm tra."},
        {"alert.more_items", "... và %1 mục khác"},
        {"alert.question", "Bạn có muốn thay nội dung này bằng *** không?"},
        {"alert.item_secret", "Khóa bí mật / Mật khẩu (%1)"},
        {"alert.item_email", "Địa chỉ Email (%1)"},
        {"alert.item_custom", "Từ khóa cần bảo vệ (%1)"},
        {"alert.btn_keep", "Giữ nguyên"},
        {"alert.btn_mask", "Che thông tin"},

        // Tray icon & menu
        {"tray.open", "Mở Clipboard Guard"},
        {"tray.turn_on", "Bật bảo vệ"},
        {"tray.turn_off", "Tắt bảo vệ"},
        {"tray.exit", "Thoát"},
        {"tray.tooltip_on", "Clipboard Guard — Đang bật\nClick: Tắt nhanh • Double-click: Mở ứng dụng"},
        {"tray.tooltip_off", "Clipboard Guard — Đang tắt\nClick: Bật nhanh • Double-click: Mở ứng dụng"}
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

QString I18n::tr(const char* key) {
    return trKey(key, key);
}

QString I18n::trKey(std::string_view key, std::string_view fallback) {
    const auto& t = table();
    const auto it = t.find(key);
    if (it == t.end()) {
        return QString::fromUtf8(fallback.data(), static_cast<qsizetype>(fallback.size()));
    }
    return QString::fromUtf8(it->second);
}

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
