#include "ui/AlertDialog.h"

#include "ui/I18n.h"
#include "ui/Theme.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

namespace csg::ui {

namespace {

QString resolveAlertGifPath() {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath("alerts/alert.gif"),
        QDir(appDir).filePath("resources/alerts/alert.gif"),
        QDir(appDir).filePath("../resources/alerts/alert.gif"),
        QDir(appDir).filePath("../../resources/alerts/alert.gif")
    };
    for (const QString& path : candidates) {
        if (QFileInfo::exists(path)) {
            return path;
        }
    }
    return {};
}

QPixmap renderShieldAlertIcon(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Soft pink-red rounded badge background
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#fee2e2"));
    p.drawRoundedRect(0, 0, size, size, 10, 10);

    // Crisp red outline shield inside
    const qreal s = static_cast<qreal>(size);
    QPainterPath shield;
    shield.moveTo(s * 0.50, s * 0.19);
    shield.lineTo(s * 0.77, s * 0.29);
    shield.lineTo(s * 0.74, s * 0.56);
    shield.quadTo(s * 0.70, s * 0.74, s * 0.50, s * 0.82);
    shield.quadTo(s * 0.30, s * 0.74, s * 0.26, s * 0.56);
    shield.lineTo(s * 0.23, s * 0.29);
    shield.closeSubpath();

    p.setPen(QPen(QColor("#dc2626"), std::max(2.0, s * 0.052), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(shield);

    // Exclamation mark inside shield
    p.setPen(QPen(QColor("#dc2626"), std::max(2.2, s * 0.058), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(s * 0.50, s * 0.38), QPointF(s * 0.50, s * 0.55));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#dc2626"));
    const qreal r = std::max(1.6, s * 0.036);
    p.drawEllipse(QPointF(s * 0.50, s * 0.65), r, r);

    return pix;
}

QString maskSecretPreview(const QString& raw) {
    if (raw.size() <= 4) {
        return QString(6, QChar(0x2022));
    }
    const qsizetype keep = std::min<qsizetype>(8, raw.size() / 2);
    return raw.left(keep) + QString(10, QChar(0x2022));
}

QString maskEmailPreview(const QString& raw) {
    const qsizetype at = raw.indexOf('@');
    if (at <= 0 || at + 2 >= raw.size()) {
        return maskSecretPreview(raw);
    }
    const QString local = raw.left(at);
    const QString domain = raw.mid(at + 1);
    const qsizetype dot = domain.lastIndexOf('.');
    if (dot <= 1) {
        return local + "@" + domain.left(1) + QString(5, QChar(0x2022));
    }
    const QString tld = domain.mid(dot);
    return local + "@" + domain.left(1) + QString(5, QChar(0x2022)) + tld;
}

} // namespace

AlertDialog::AlertDialog(
    int secretCount,
    int emailCount,
    int customCount,
    const QStringList& secretItems,
    const QStringList& emailItems,
    const QStringList& customItems,
    QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(I18n::tr("alert.window_title"));
    setWindowIcon(I18n::createAppIcon());
    // Method B: remove X close button & force explicit choice between Keep Original / Hide Info.
    setWindowFlags(Qt::Dialog | Qt::WindowTitleHint | Qt::CustomizeWindowHint | Qt::WindowStaysOnTopHint);
    setWindowModality(Qt::NonModal);
    setFixedWidth(440);

    const bool dark = Theme::isDarkMode();
    Theme::applyWindowTitleBar(this, dark);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(14);

    // Main bordered card
    auto* card = new QFrame(this);
    card->setStyleSheet(dark
        ? "QFrame { background-color: #0d121b; border: 1.5px solid #ef4444; border-radius: 10px; }"
        : "QFrame { background-color: #ffffff; border: 1.5px solid #fca5a5; border-radius: 10px; }");
    auto* cardLay = new QVBoxLayout(card);
    cardLay->setContentsMargins(16, 16, 16, 14);
    cardLay->setSpacing(12);

    // Header row: Shield Icon + Title + Total count subtitle
    auto* headerRow = new QHBoxLayout();
    headerRow->setSpacing(12);

    auto* iconLbl = new QLabel(card);
    iconLbl->setFixedSize(54, 54);
    iconLbl->setAlignment(Qt::AlignCenter);
    iconLbl->setStyleSheet(dark
        ? "border: none; background: #1e293b; border-radius: 10px;"
        : "border: none; background: #fef2f2; border-radius: 10px;");

    const QString gifPath = resolveAlertGifPath();
    if (!gifPath.isEmpty()) {
        auto movie = std::make_unique<QMovie>(gifPath);
        if (movie->isValid()) {
            movie->setScaledSize(QSize(50, 50));
            iconLbl->setMovie(movie.get());
            movie->start();
            gifMovie_ = std::move(movie);
        }
    }
    if (!gifMovie_) {
        iconLbl->setPixmap(renderShieldAlertIcon(50));
    }
    headerRow->addWidget(iconLbl, 0, Qt::AlignVCenter);

    auto* titleCol = new QVBoxLayout();
    titleCol->setContentsMargins(0, 0, 0, 0);
    titleCol->setSpacing(2);

    auto* titleLbl = new QLabel(I18n::tr("alert.headline"), card);
    titleLbl->setStyleSheet(dark
        ? "color: #ffffff; font-size: 14.5px; font-weight: 700; border: none; background: transparent;"
        : "color: #dc2626; font-size: 14.5px; font-weight: 700; border: none; background: transparent;");
    titleCol->addWidget(titleLbl);

    const int totalCount = secretCount + emailCount + customCount;
    auto* subLbl = new QLabel(I18n::tr("alert.subtitle").arg(totalCount), card);
    subLbl->setStyleSheet(dark
        ? "color: #94a3b8; font-size: 12px; border: none; background: transparent;"
        : "color: #64748b; font-size: 12px; border: none; background: transparent;");
    titleCol->addWidget(subLbl);

    headerRow->addLayout(titleCol, 1);
    cardLay->addLayout(headerRow);

    // Category sections
    auto addCategory = [&](const QString& iconGlyph,
                           const QString& heading,
                           int totalInCategory,
                           const QStringList& items,
                           int mode /* 0=secret, 1=email, 2=custom */) {
        auto* secWrap = new QVBoxLayout();
        secWrap->setContentsMargins(0, 2, 0, 2);
        secWrap->setSpacing(4);

        auto* headLbl = new QLabel(iconGlyph + "  " + heading, card);
        headLbl->setStyleSheet(dark
            ? "color: #f8fafc; font-size: 12.5px; font-weight: 700; border: none; background: transparent;"
            : "color: #0f172a; font-size: 12.5px; font-weight: 700; border: none; background: transparent;");
        secWrap->addWidget(headLbl);

        QFont monoFont("Consolas", 9);
        const QFontMetrics fm(monoFont);
        QStringList lines;
        const qsizetype shown = std::min<qsizetype>(items.size(), 2);
        for (qsizetype i = 0; i < shown; ++i) {
            QString formatted = items[i];
            if (mode == 0) formatted = maskSecretPreview(formatted);
            else if (mode == 1) formatted = maskEmailPreview(formatted);
            lines << fm.elidedText(formatted, Qt::ElideRight, 355);
        }
        const int remaining = std::max(totalInCategory - static_cast<int>(shown), static_cast<int>(items.size() - shown));
        if (remaining > 0) {
            lines << I18n::tr("alert.more_items").arg(remaining);
        }

        if (!lines.isEmpty()) {
            auto* listLbl = new QLabel(lines.join('\n'), card);
            listLbl->setFont(monoFont);
            listLbl->setStyleSheet(dark
                ? "color: #cbd5e1; font-size: 12px; line-height: 1.4; padding-left: 16px; border: none; background: transparent;"
                : "color: #475569; font-size: 12px; line-height: 1.4; padding-left: 16px; border: none; background: transparent;");
            secWrap->addWidget(listLbl);
        }
        cardLay->addLayout(secWrap);
    };

    if (secretCount > 0) {
        addCategory(QString::fromUtf8("\xF0\x9F\x94\x91"), I18n::tr("alert.item_secret").arg(secretCount), secretCount, secretItems, 0);
    }
    if (emailCount > 0) {
        addCategory(QString::fromUtf8("\xE2\x9C\x89"), I18n::tr("alert.item_email").arg(emailCount), emailCount, emailItems, 1);
    }
    if (customCount > 0) {
        addCategory(QString::fromUtf8("\xF0\x9F\x8F\xB7"), I18n::tr("alert.item_custom").arg(customCount), customCount, customItems, 2);
    }

    auto* questionLbl = new QLabel(I18n::tr("alert.question"), card);
    questionLbl->setWordWrap(true);
    questionLbl->setStyleSheet(dark
        ? "color: #cbd5e1; font-size: 12px; border: none; background: transparent; margin-top: 4px;"
        : "color: #334155; font-size: 12px; border: none; background: transparent; margin-top: 4px;");
    cardLay->addWidget(questionLbl);

    root->addWidget(card);

    // Bottom row: 2 equal-width 50/50 buttons ("Giữ nguyên" | "Che thông tin")
    auto* btnRow = new QHBoxLayout();
    btnRow->setSpacing(12);

    auto* keepBtn = new QPushButton(I18n::tr("alert.btn_keep"), this);
    keepBtn->setCursor(Qt::PointingHandCursor);
    keepBtn->setMinimumHeight(38);
    keepBtn->setStyleSheet(dark
        ? "QPushButton { background-color: #111827; color: #f1f5f9; border: 1px solid #334155; border-radius: 8px; padding: 6px 14px; font-size: 13px; font-weight: 600; }"
          "QPushButton:hover { background-color: #1e293b; border-color: #475569; }"
        : "QPushButton { background-color: #ffffff; color: #334155; border: 1px solid #cbd5e1; border-radius: 8px; padding: 6px 14px; font-size: 13px; font-weight: 600; }"
          "QPushButton:hover { background-color: #f8fafc; border-color: #94a3b8; }");

    auto* maskBtn = new QPushButton(I18n::tr("alert.btn_mask"), this);
    maskBtn->setCursor(Qt::PointingHandCursor);
    maskBtn->setMinimumHeight(38);
    maskBtn->setDefault(true);
    maskBtn->setStyleSheet(
        "QPushButton { background-color: #dc2626; color: #ffffff; border: 1px solid #b91c1c; border-radius: 8px; padding: 6px 16px; font-size: 13px; font-weight: 700; }"
        "QPushButton:hover { background-color: #b91c1c; }"
        "QPushButton:pressed { background-color: #991b1b; }");

    connect(keepBtn, &QPushButton::clicked, this, [this]() {
        shouldMask_ = false;
        explicitlyChosen_ = true;
        accept();
    });
    connect(maskBtn, &QPushButton::clicked, this, [this]() {
        shouldMask_ = true;
        explicitlyChosen_ = true;
        accept();
    });

    btnRow->addWidget(keepBtn, 1);
    btnRow->addWidget(maskBtn, 1);
    root->addLayout(btnRow);

    adjustSize();
}

AlertDialog::~AlertDialog() {
    if (gifMovie_) {
        gifMovie_->stop();
    }
}

void AlertDialog::forceCloseWithoutResolve() {
    allowProgrammaticClose_ = true;
    explicitlyChosen_ = false;
    hide();
    QDialog::reject();
}

void AlertDialog::closeEvent(QCloseEvent* event) {
    if (explicitlyChosen_ || allowProgrammaticClose_) {
        event->accept();
        hide();
    } else {
        event->ignore();
    }
}

void AlertDialog::reject() {
    // Block Esc key dismissal — user must explicitly choose Keep Original or Hide Info.
}

} // namespace csg::ui
