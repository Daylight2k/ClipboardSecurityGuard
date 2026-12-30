#include "ui/MainWindow.h"

#include "ui/I18n.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QVBoxLayout>

namespace csg::ui {

namespace {

QString resolveStatusGifPath(bool enabled) {
    const QString fileName = enabled ? "on.gif" : "off.gif";
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath("status/" + fileName),
        QDir(appDir).filePath("resources/status/" + fileName),
        QDir(appDir).filePath("../resources/status/" + fileName),
        QDir(appDir).filePath("../../resources/status/" + fileName)
    };
    for (const QString& path : candidates) {
        if (QFileInfo::exists(path)) {
            return path;
        }
    }
    return {};
}

QPixmap renderFallbackStatusIcon(bool enabled, int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = static_cast<qreal>(size);
    QPainterPath shield;
    shield.moveTo(s * 0.50, s * 0.08);
    shield.lineTo(s * 0.86, s * 0.21);
    shield.lineTo(s * 0.81, s * 0.58);
    shield.quadTo(s * 0.75, s * 0.82, s * 0.50, s * 0.92);
    shield.quadTo(s * 0.25, s * 0.82, s * 0.19, s * 0.58);
    shield.lineTo(s * 0.14, s * 0.21);
    shield.closeSubpath();

    p.setPen(Qt::NoPen);
    p.setBrush(enabled ? QColor("#16a34a") : QColor("#94a3b8"));
    p.drawPath(shield);

    p.setPen(QPen(Qt::white, std::max(3.0, s * 0.075), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (enabled) {
        p.drawLine(QPointF(s * 0.34, s * 0.52), QPointF(s * 0.45, s * 0.63));
        p.drawLine(QPointF(s * 0.45, s * 0.63), QPointF(s * 0.67, s * 0.39));
    } else {
        p.drawLine(QPointF(s * 0.36, s * 0.50), QPointF(s * 0.64, s * 0.50));
    }
    return pix;
}

std::vector<std::string> splitLines(const QString& text) {
    std::vector<std::string> out;
    for (const QString& line : text.split('\n')) {
        const QString t = line.trimmed();
        if (!t.isEmpty()) {
            out.push_back(t.toStdString());
        }
    }
    return out;
}

QString joinLines(const std::vector<std::string>& items) {
    QStringList list;
    for (const auto& s : items) {
        list << QString::fromStdString(s);
    }
    return list.join('\n');
}

} // namespace

MainWindow::MainWindow(core::CopyGuardController& controller, QWidget* parent)
    : QWidget(parent),
      controller_(controller) {
    setWindowTitle(I18n::tr("app.title"));
    setWindowIcon(I18n::createAppIcon());
    setFixedSize(480, 358);

    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(12);

    // -------------------------------------------------------------------------
    // LEFT COLUMN: Status GIF + ON/OFF Switch + Auto-start + Language pills
    // -------------------------------------------------------------------------
    auto* leftCard = new QFrame(this);
    leftCard->setObjectName("CardFrame");
    leftCard->setFixedWidth(182);
    auto* leftLay = new QVBoxLayout(leftCard);
    leftLay->setContentsMargins(12, 14, 12, 12);
    leftLay->setSpacing(10);

    gifLabel_ = new QLabel(leftCard);
    gifLabel_->setFixedSize(136, 136);
    gifLabel_->setAlignment(Qt::AlignCenter);
    gifLabel_->setStyleSheet("background-color: #f8fafc; border: 1px solid #e2e8f0; border-radius: 12px;");
    leftLay->addWidget(gifLabel_, 0, Qt::AlignHCenter);

    toggleSwitch_ = new ToggleSwitch(leftCard);
    leftLay->addWidget(toggleSwitch_, 0, Qt::AlignHCenter);

    statusLabel_ = new QLabel(leftCard);
    statusLabel_->setAlignment(Qt::AlignCenter);
    statusLabel_->setStyleSheet("font-size: 13px; font-weight: 700; background: transparent;");
    leftLay->addWidget(statusLabel_);

    leftLay->addStretch(1);

    // Aligned mini-switch rows anchored at the bottom: Mask mode, Auto-start & Light/Dark
    auto* maskRow = new QHBoxLayout();
    maskRow->setSpacing(8);
    maskRow->setContentsMargins(4, 0, 0, 0);
    maskModeSwitch_ = new ToggleSwitch(leftCard);
    maskModeSwitch_->setFixedSize(40, 22);
    maskModeSwitch_->setTrackColors(QColor("#9ca3af"), QColor("#10b981"));
    maskModeLabel_ = new QLabel(I18n::tr("main.mask_full"), leftCard);
    maskModeLabel_->setStyleSheet("font-size: 11.5px; background: transparent;");
    maskRow->addWidget(maskModeSwitch_);
    maskRow->addWidget(maskModeLabel_, 1);
    leftLay->addLayout(maskRow);

    auto* autoRow = new QHBoxLayout();
    autoRow->setSpacing(8);
    autoRow->setContentsMargins(4, 0, 0, 0);
    autoStartSwitch_ = new ToggleSwitch(leftCard);
    autoStartSwitch_->setFixedSize(40, 22);
    autoStartSwitch_->setTrackColors(QColor("#9ca3af"), QColor("#0078d4"));
    autoStartSwitch_->setIconMode(SwitchIconMode::WindowsLogo);
    autoStartLabel_ = new QLabel(I18n::tr("main.auto_start"), leftCard);
    autoStartLabel_->setStyleSheet("font-size: 11.5px; background: transparent;");
    autoRow->addWidget(autoStartSwitch_);
    autoRow->addWidget(autoStartLabel_, 1);
    leftLay->addLayout(autoRow);

    auto* themeRow = new QHBoxLayout();
    themeRow->setSpacing(8);
    themeRow->setContentsMargins(4, 0, 0, 0);
    themeSwitch_ = new ToggleSwitch(leftCard);
    themeSwitch_->setFixedSize(40, 22);
    themeSwitch_->setTrackColors(QColor("#e2e8f0"), QColor("#1e293b"));
    themeSwitch_->setIconMode(SwitchIconMode::ThemeSunMoon);
    themeLabel_ = new QLabel(I18n::tr("main.theme_light"), leftCard);
    themeLabel_->setStyleSheet("font-size: 11.5px; background: transparent;");
    themeRow->addWidget(themeSwitch_);
    themeRow->addWidget(themeLabel_, 1);
    leftLay->addLayout(themeRow);

    connect(maskModeSwitch_, &ToggleSwitch::clicked, this, [this](bool isPartial) {
        if (loading_) return;
        maskModeLabel_->setText(I18n::tr(isPartial ? "main.mask_partial" : "main.mask_full"));
        persistRightAndLeftSettings();
    });
    connect(autoStartSwitch_, &ToggleSwitch::clicked, this, [this](bool) {
        if (!loading_) persistRightAndLeftSettings();
    });
    connect(themeSwitch_, &ToggleSwitch::clicked, this, [this](bool isDark) {
        if (loading_) return;
        persistRightAndLeftSettings();
        applyTheme(isDark);
        emit themeChanged(isDark);
    });

    root->addWidget(leftCard);

    // -------------------------------------------------------------------------
    // RIGHT COLUMN: 1 : 2 vertical ratio (Top: 2 checkboxes, Bottom: Tall input)
    // -------------------------------------------------------------------------
    auto* rightCol = new QVBoxLayout();
    rightCol->setContentsMargins(0, 0, 0, 0);
    rightCol->setSpacing(10);

    // Top card (ratio 1)
    auto* rulesCard = new QFrame(this);
    rulesCard->setObjectName("CardFrame");
    auto* rulesLay = new QVBoxLayout(rulesCard);
    rulesLay->setContentsMargins(14, 12, 14, 12);
    rulesLay->setSpacing(8);

    rulesTitleLabel_ = new QLabel(rulesCard);
    rulesTitleLabel_->setStyleSheet("font-size: 12.5px; font-weight: 700; color: #0f172a; background: transparent;");
    rulesLay->addWidget(rulesTitleLabel_);

    secretsCheck_ = new QCheckBox(rulesCard);
    secretsCheck_->setStyleSheet("font-size: 12.5px; background: transparent;");
    emailCheck_ = new QCheckBox(rulesCard);
    emailCheck_->setStyleSheet("font-size: 12.5px; background: transparent;");

    rulesLay->addWidget(secretsCheck_);
    rulesLay->addWidget(emailCheck_);
    rulesLay->addStretch(1);

    // Bottom card (ratio 2)
    auto* kwCard = new QFrame(this);
    kwCard->setObjectName("CardFrame");
    auto* kwLay = new QVBoxLayout(kwCard);
    kwLay->setContentsMargins(14, 12, 14, 12);
    kwLay->setSpacing(6);

    keywordsTitleLabel_ = new QLabel(kwCard);
    keywordsTitleLabel_->setStyleSheet("font-size: 12.5px; font-weight: 700; color: #0f172a; background: transparent;");
    kwLay->addWidget(keywordsTitleLabel_);

    keywordsEdit_ = new QPlainTextEdit(kwCard);
    keywordsEdit_->setStyleSheet(
        "QPlainTextEdit { background-color: #f8fafc; border: 1px solid #cbd5e1; border-radius: 7px; padding: 6px 8px; font-size: 12.5px; color: #0f172a; }"
        "QPlainTextEdit:focus { background-color: #ffffff; border: 1.5px solid #2563eb; }");
    kwLay->addWidget(keywordsEdit_, 1);

    rightCol->addWidget(rulesCard, 1);
    rightCol->addWidget(kwCard, 2);

    root->addLayout(rightCol, 1);

    // Auto-save debounce for text box
    saveDebounce_.setSingleShot(true);
    saveDebounce_.setInterval(250);
    connect(&saveDebounce_, &QTimer::timeout, this, &MainWindow::persistRightAndLeftSettings);

    connect(toggleSwitch_, &ToggleSwitch::clicked, this, [this](bool checked) {
        if (loading_) return;
        controller_.setEnabled(checked);
    });
    connect(secretsCheck_, &QCheckBox::toggled, this, [this]() {
        if (!loading_) persistRightAndLeftSettings();
    });
    connect(emailCheck_, &QCheckBox::toggled, this, [this]() {
        if (!loading_) persistRightAndLeftSettings();
    });
    connect(keywordsEdit_, &QPlainTextEdit::textChanged, this, [this]() {
        if (!loading_) saveDebounce_.start();
    });

    connect(&controller_, &core::CopyGuardController::enabledChanged, this, [this](bool en) {
        loading_ = true;
        toggleSwitch_->setCheckedAnimated(en, true);
        loading_ = false;
        updateStatusGif(en);
        applyTheme(controller_.settings().darkMode);
    });

    leftCard->installEventFilter(this);
    gifLabel_->installEventFilter(this);
    statusLabel_->installEventFilter(this);
    rulesCard->installEventFilter(this);
    rulesTitleLabel_->installEventFilter(this);
    kwCard->installEventFilter(this);
    keywordsTitleLabel_->installEventFilter(this);

    rulesTitleLabel_->setText(I18n::tr("main.rules_title"));
    secretsCheck_->setText(I18n::tr("main.rule_secrets"));
    emailCheck_->setText(I18n::tr("main.rule_email"));
    keywordsTitleLabel_->setText(I18n::tr("main.keywords_title"));
    keywordsEdit_->setPlaceholderText(I18n::tr("main.keywords_hint"));

    syncFromController();
    applyTheme(controller_.settings().darkMode);
}

MainWindow::~MainWindow() {
    if (statusMovie_) {
        statusMovie_->stop();
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (keywordsEdit_) {
        keywordsEdit_->clearFocus();
    }
    if (saveDebounce_.isActive()) {
        saveDebounce_.stop();
        persistRightAndLeftSettings();
    }
    hide();
    event->ignore();
}

void MainWindow::mousePressEvent(QMouseEvent* event) {
    if (keywordsEdit_ && keywordsEdit_->hasFocus()) {
        keywordsEdit_->clearFocus();
        if (saveDebounce_.isActive()) {
            saveDebounce_.stop();
            persistRightAndLeftSettings();
        }
    }
    QWidget::mousePressEvent(event);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseButtonPress) {
        if (keywordsEdit_ && keywordsEdit_->hasFocus()) {
            keywordsEdit_->clearFocus();
            if (saveDebounce_.isActive()) {
                saveDebounce_.stop();
                persistRightAndLeftSettings();
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void MainWindow::changeEvent(QEvent* event) {
    if (event->type() == QEvent::ActivationChange && !isActiveWindow()) {
        if (keywordsEdit_ && keywordsEdit_->hasFocus()) {
            keywordsEdit_->clearFocus();
            if (saveDebounce_.isActive()) {
                saveDebounce_.stop();
                persistRightAndLeftSettings();
            }
        }
    }
    QWidget::changeEvent(event);
}

void MainWindow::syncFromController() {
    loading_ = true;
    const auto& s = controller_.settings();
    toggleSwitch_->setCheckedAnimated(s.enabled, false);
    maskModeSwitch_->setCheckedAnimated(s.partialMask, false);
    maskModeLabel_->setText(I18n::tr(s.partialMask ? "main.mask_partial" : "main.mask_full"));
    autoStartSwitch_->setCheckedAnimated(s.startWithWindows, false);
    secretsCheck_->setChecked(s.detectSecrets);
    emailCheck_->setChecked(s.detectEmail);
    keywordsEdit_->setPlainText(joinLines(s.customPatterns));

    themeSwitch_->setCheckedAnimated(s.darkMode, false);

    loading_ = false;
    updateStatusGif(s.enabled);
}

void MainWindow::updateStatusGif(bool enabled) {
    if (gifInitialized_ && currentGifState_ == enabled) {
        return;
    }
    gifInitialized_ = true;
    currentGifState_ = enabled;

    if (statusMovie_) {
        statusMovie_->stop();
        gifLabel_->setMovie(nullptr);
        statusMovie_.reset();
    }

    const QString gifPath = resolveStatusGifPath(enabled);
    if (!gifPath.isEmpty()) {
        auto movie = std::make_unique<QMovie>(gifPath);
        if (movie->isValid()) {
            movie->setScaledSize(QSize(124, 124));
            gifLabel_->setMovie(movie.get());
            movie->start();
            statusMovie_ = std::move(movie);
            return;
        }
    }
    gifLabel_->setPixmap(renderFallbackStatusIcon(enabled, 92));
}

void MainWindow::applyTheme(bool darkMode) {
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance())) {
        Theme::apply(*app, darkMode);
    }
    Theme::applyWindowTitleBar(this, darkMode);

    const bool en = controller_.isEnabled();
    statusLabel_->setText(I18n::tr(en ? "main.status_on" : "main.status_off"));
    themeLabel_->setText(I18n::tr(darkMode ? "main.theme_dark" : "main.theme_light"));
    if (darkMode) {
        statusLabel_->setStyleSheet(en
            ? "font-size: 13px; font-weight: 700; color: #4ade80; background: transparent;"
            : "font-size: 13px; font-weight: 700; color: #94a3b8; background: transparent;");
        gifLabel_->setStyleSheet("background-color: #0b1120; border: 1px solid #1e293b; border-radius: 12px;");
        rulesTitleLabel_->setStyleSheet("font-size: 12.5px; font-weight: 700; color: #f8fafc; background: transparent;");
        keywordsTitleLabel_->setStyleSheet("font-size: 12.5px; font-weight: 700; color: #f8fafc; background: transparent;");
        keywordsEdit_->setStyleSheet(
            "QPlainTextEdit { background-color: #0b1120; border: 1px solid #334155; border-radius: 7px; padding: 6px 8px; font-size: 12.5px; color: #f1f5f9; }"
            "QPlainTextEdit:focus { background-color: #0f172a; border: 1.5px solid #3b82f6; }");
        maskModeLabel_->setStyleSheet("font-size: 11.5px; color: #e2e8f0; background: transparent;");
        autoStartLabel_->setStyleSheet("font-size: 11.5px; color: #e2e8f0; background: transparent;");
        themeLabel_->setStyleSheet("font-size: 11.5px; color: #e2e8f0; background: transparent;");
    } else {
        statusLabel_->setStyleSheet(en
            ? "font-size: 13px; font-weight: 700; color: #15803d; background: transparent;"
            : "font-size: 13px; font-weight: 700; color: #64748b; background: transparent;");
        gifLabel_->setStyleSheet("background-color: #f8fafc; border: 1px solid #e2e8f0; border-radius: 12px;");
        rulesTitleLabel_->setStyleSheet("font-size: 12.5px; font-weight: 700; color: #0f172a; background: transparent;");
        keywordsTitleLabel_->setStyleSheet("font-size: 12.5px; font-weight: 700; color: #0f172a; background: transparent;");
        keywordsEdit_->setStyleSheet(
            "QPlainTextEdit { background-color: #f8fafc; border: 1px solid #cbd5e1; border-radius: 7px; padding: 6px 8px; font-size: 12.5px; color: #0f172a; }"
            "QPlainTextEdit:focus { background-color: #ffffff; border: 1.5px solid #2563eb; }");
        maskModeLabel_->setStyleSheet("font-size: 11.5px; color: #334155; background: transparent;");
        autoStartLabel_->setStyleSheet("font-size: 11.5px; color: #334155; background: transparent;");
        themeLabel_->setStyleSheet("font-size: 11.5px; color: #334155; background: transparent;");
    }
    update();
}

void MainWindow::persistRightAndLeftSettings() {
    if (loading_) return;
    core::UserSettings s = controller_.settings();
    s.partialMask = maskModeSwitch_->isChecked();
    s.startWithWindows = autoStartSwitch_->isChecked();
    s.darkMode = themeSwitch_->isChecked();
    s.detectSecrets = secretsCheck_->isChecked();
    s.detectEmail = emailCheck_->isChecked();
    s.customPatterns = splitLines(keywordsEdit_->toPlainText());
    controller_.updateSettings(s);
}

} // namespace csg::ui
