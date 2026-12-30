#include "ui/MainWindow.h"

#include "ui/I18n.h"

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

    leftLay->addSpacing(4);

    autoStartCheck_ = new QCheckBox(leftCard);
    autoStartCheck_->setStyleSheet("font-size: 12px; background: transparent;");
    leftLay->addWidget(autoStartCheck_, 0, Qt::AlignHCenter);

    leftLay->addStretch(1);

    // Compact language switcher (VI | EN | KO)
    auto* langRow = new QHBoxLayout();
    langRow->setSpacing(4);
    langRow->setContentsMargins(0, 0, 0, 0);
    langGroup_ = new QButtonGroup(this);
    langGroup_->setExclusive(true);

    auto makeLangBtn = [&](const QString& label, const QString& code) {
        auto* btn = new QPushButton(label, leftCard);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFixedHeight(24);
        btn->setProperty("langCode", code);
        btn->setStyleSheet(
            "QPushButton { background: #f1f5f9; color: #475569; border: 1px solid #e2e8f0; border-radius: 5px; font-size: 11px; font-weight: 600; padding: 0 6px; }"
            "QPushButton:hover { background: #e2e8f0; }"
            "QPushButton:checked { background: #2563eb; color: #ffffff; border-color: #2563eb; }");
        langGroup_->addButton(btn);
        langRow->addWidget(btn);
        connect(btn, &QPushButton::clicked, this, [this, code]() {
            if (loading_) return;
            I18n::setLanguageCode(code.toStdString());
            persistRightAndLeftSettings();
            retranslateUi();
            emit languageChanged();
        });
        return btn;
    };

    viBtn_ = makeLangBtn("VI", "vi");
    enBtn_ = makeLangBtn("EN", "en");
    koBtn_ = makeLangBtn("KO", "ko");
    leftLay->addLayout(langRow);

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
    connect(autoStartCheck_, &QCheckBox::toggled, this, [this]() {
        if (!loading_) persistRightAndLeftSettings();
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
        retranslateUi();
    });

    leftCard->installEventFilter(this);
    gifLabel_->installEventFilter(this);
    statusLabel_->installEventFilter(this);
    rulesCard->installEventFilter(this);
    rulesTitleLabel_->installEventFilter(this);
    kwCard->installEventFilter(this);
    keywordsTitleLabel_->installEventFilter(this);

    syncFromController();
    retranslateUi();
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
    autoStartCheck_->setChecked(s.startWithWindows);
    secretsCheck_->setChecked(s.detectSecrets);
    emailCheck_->setChecked(s.detectEmail);
    keywordsEdit_->setPlainText(joinLines(s.customPatterns));

    if (s.language == "en") enBtn_->setChecked(true);
    else if (s.language == "ko") koBtn_->setChecked(true);
    else viBtn_->setChecked(true);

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

void MainWindow::retranslateUi() {
    setWindowTitle(I18n::tr("app.title"));
    const bool en = controller_.isEnabled();
    statusLabel_->setText(I18n::tr(en ? "main.status_on" : "main.status_off"));
    statusLabel_->setStyleSheet(en
        ? "font-size: 13px; font-weight: 700; color: #15803d; background: transparent;"
        : "font-size: 13px; font-weight: 700; color: #64748b; background: transparent;");

    autoStartCheck_->setText(I18n::tr("main.auto_start"));
    rulesTitleLabel_->setText(I18n::tr("main.rules_title"));
    secretsCheck_->setText(I18n::tr("main.rule_secrets"));
    emailCheck_->setText(I18n::tr("main.rule_email"));
    keywordsTitleLabel_->setText(I18n::tr("main.keywords_title"));
    keywordsEdit_->setPlaceholderText(I18n::tr("main.keywords_hint"));
}

void MainWindow::persistRightAndLeftSettings() {
    if (loading_) return;
    core::UserSettings s = controller_.settings();
    s.startWithWindows = autoStartCheck_->isChecked();
    s.detectSecrets = secretsCheck_->isChecked();
    s.detectEmail = emailCheck_->isChecked();
    s.customPatterns = splitLines(keywordsEdit_->toPlainText());
    s.language = I18n::currentLanguageCode();
    controller_.updateSettings(s);
}

} // namespace csg::ui
