#include "ui/AlertDialog.h"

#include "ui/I18n.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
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

QPixmap renderRedAlertIcon(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#fee2e2"));
    p.drawRoundedRect(0, 0, size, size, 12, 12);

    const int pad = size / 5;
    p.setBrush(QColor("#dc2626"));
    p.drawEllipse(pad, pad, size - pad * 2, size - pad * 2);

    p.setPen(QPen(Qt::white, std::max(3.0, size * 0.08), Qt::SolidLine, Qt::RoundCap));
    const qreal cx = size * 0.5;
    p.drawLine(QPointF(cx, size * 0.34), QPointF(cx, size * 0.56));
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    const qreal dotR = std::max(2.2, size * 0.045);
    p.drawEllipse(QPointF(cx, size * 0.67), dotR, dotR);
    return pix;
}

QString formatDetectedLines(const QStringList& items, const QFont& font, int maxWidthPx) {
    const QFontMetrics fm(font);
    QStringList lines;
    const qsizetype count = std::min<qsizetype>(items.size(), 2);
    for (qsizetype i = 0; i < count; ++i) {
        lines << fm.elidedText(items[i], Qt::ElideRight, maxWidthPx);
    }
    if (items.size() > 2) {
        lines << "...";
    }
    return lines.join('\n');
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
    // Method B: remove X close button & force explicit choice between Keep Original / Hide It.
    setWindowFlags(Qt::Dialog | Qt::WindowTitleHint | Qt::CustomizeWindowHint | Qt::WindowStaysOnTopHint);
    setWindowModality(Qt::NonModal);
    setFixedWidth(410);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 14);
    root->setSpacing(14);

    // Top red-accent card: GIF + Red Title + Detected Items
    auto* card = new QFrame(this);
    card->setStyleSheet(
        "QFrame { background-color: #ffffff; border: 1.5px solid #fca5a5; border-radius: 10px; }");
    auto* cardLay = new QHBoxLayout(card);
    cardLay->setContentsMargins(12, 12, 14, 12);
    cardLay->setSpacing(12);

    auto* gifLabel = new QLabel(card);
    gifLabel->setFixedSize(68, 68);
    gifLabel->setAlignment(Qt::AlignCenter);
    gifLabel->setStyleSheet("background: #fef2f2; border: none; border-radius: 10px;");

    const QString gifPath = resolveAlertGifPath();
    if (!gifPath.isEmpty()) {
        auto movie = std::make_unique<QMovie>(gifPath);
        if (movie->isValid()) {
            movie->setScaledSize(QSize(64, 64));
            gifLabel->setMovie(movie.get());
            movie->start();
            gifMovie_ = std::move(movie);
        }
    }
    if (!gifMovie_) {
        gifLabel->setPixmap(renderRedAlertIcon(64));
    }

    auto* textCol = new QVBoxLayout();
    textCol->setContentsMargins(0, 0, 0, 0);
    textCol->setSpacing(6);

    auto* titleLbl = new QLabel(I18n::tr("alert.headline"), card);
    titleLbl->setWordWrap(true);
    titleLbl->setStyleSheet("color: #dc2626; font-size: 14px; font-weight: 700; border: none; background: transparent;");
    textCol->addWidget(titleLbl);

    auto addCategoryBlock = [&](const QString& heading, const QStringList& matchedList) {
        auto* catLbl = new QLabel("• " + heading, card);
        catLbl->setWordWrap(true);
        catLbl->setStyleSheet("color: #334155; font-size: 12.5px; font-weight: 600; border: none; background: transparent;");
        textCol->addWidget(catLbl);

        if (!matchedList.isEmpty()) {
            auto* matchedLbl = new QLabel(card);
            matchedLbl->setFixedWidth(266);
            matchedLbl->setStyleSheet(
                "background-color: #fef2f2; color: #991b1b; border: 1px solid #fecaca; "
                "border-radius: 5px; padding: 4px 8px; font-size: 11.5px; font-weight: 500;");
            QFont f = matchedLbl->font();
            f.setPixelSize(12);
            matchedLbl->setFont(f);
            matchedLbl->setText(formatDetectedLines(matchedList, f, 248));
            textCol->addWidget(matchedLbl);
        }
    };

    if (secretCount > 0) {
        addCategoryBlock(I18n::tr("alert.item_secret").arg(secretCount), secretItems);
    }
    if (emailCount > 0) {
        addCategoryBlock(I18n::tr("alert.item_email").arg(emailCount), emailItems);
    }
    if (customCount > 0) {
        addCategoryBlock(I18n::tr("alert.item_custom").arg(customCount), customItems);
    }

    auto* questionLbl = new QLabel(I18n::tr("alert.question"), card);
    questionLbl->setWordWrap(true);
    questionLbl->setStyleSheet("color: #64748b; font-size: 12px; border: none; background: transparent; margin-top: 2px;");
    textCol->addWidget(questionLbl);

    cardLay->addWidget(gifLabel, 0, Qt::AlignTop);
    cardLay->addLayout(textCol, 1);
    root->addWidget(card);

    // Bottom row: 2 clean buttons (Keep Original / Hide with ***)
    auto* btnRow = new QHBoxLayout();
    btnRow->setSpacing(10);
    btnRow->addStretch(1);

    auto* keepBtn = new QPushButton(I18n::tr("alert.btn_keep"), this);
    keepBtn->setCursor(Qt::PointingHandCursor);
    keepBtn->setMinimumHeight(34);
    keepBtn->setMinimumWidth(116);
    keepBtn->setStyleSheet(
        "QPushButton { background-color: #ffffff; color: #334155; border: 1px solid #cbd5e1; border-radius: 7px; padding: 6px 14px; font-weight: 600; }"
        "QPushButton:hover { background-color: #f8fafc; border-color: #94a3b8; }");

    auto* maskBtn = new QPushButton(I18n::tr("alert.btn_mask"), this);
    maskBtn->setCursor(Qt::PointingHandCursor);
    maskBtn->setMinimumHeight(34);
    maskBtn->setMinimumWidth(134);
    maskBtn->setDefault(true);
    maskBtn->setStyleSheet(
        "QPushButton { background-color: #dc2626; color: #ffffff; border: 1px solid #b91c1c; border-radius: 7px; padding: 6px 16px; font-weight: 700; }"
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

    btnRow->addWidget(keepBtn);
    btnRow->addWidget(maskBtn);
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
    // Block Esc key dismissal — user must explicitly choose Keep Original or Hide It.
}

} // namespace csg::ui
