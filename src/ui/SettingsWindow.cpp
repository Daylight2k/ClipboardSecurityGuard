#include "ui/SettingsWindow.h"

#include "analysis/RuleEngine.h"
#include "common/Constants.h"
#include "platform/windows/ForegroundProcessResolver.h"
#include "policy/TrustedAppStore.h"
#include "storage/Database.h"
#include "ui/I18n.h"

#include <Windows.h>

#include <QAbstractSpinBox>
#include <QEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QScrollBar>
#include <QSettings>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <cmath>

namespace csg::ui {

namespace {

class NoWheelFilter : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject* obj, QEvent* event) override {
        if (event != nullptr && event->type() == QEvent::Wheel) {
            event->ignore();
            return true; // Prevent accidental wheel changes; let parent scroll instead.
        }
        return QObject::eventFilter(obj, event);
    }
};

// Enables click-and-drag horizontal scrolling (and wheel horizontal scrolling) on the pill tab strip.
class HorizontalDragScrollFilter : public QObject {
public:
    explicit HorizontalDragScrollFilter(QScrollArea* scrollArea)
        : QObject(scrollArea), scrollArea_(scrollArea) {}

protected:
    bool eventFilter(QObject* obj, QEvent* event) override {
        if (!scrollArea_ || !event) {
            return QObject::eventFilter(obj, event);
        }
        switch (event->type()) {
            case QEvent::MouseButtonPress: {
                auto* me = static_cast<QMouseEvent*>(event);
                if (me->button() == Qt::LeftButton) {
                    pressed_ = true;
                    dragging_ = false;
                    pressGlobalX_ = me->globalPosition().x();
                    startScrollVal_ = scrollArea_->horizontalScrollBar()->value();
                }
                break;
            }
            case QEvent::MouseMove: {
                if (pressed_) {
                    auto* me = static_cast<QMouseEvent*>(event);
                    const qreal dx = me->globalPosition().x() - pressGlobalX_;
                    if (!dragging_ && std::abs(dx) > 5.0) {
                        dragging_ = true;
                        scrollArea_->viewport()->setCursor(Qt::ClosedHandCursor);
                    }
                    if (dragging_) {
                        scrollArea_->horizontalScrollBar()->setValue(startScrollVal_ - static_cast<int>(dx));
                        return true;
                    }
                }
                break;
            }
            case QEvent::MouseButtonRelease: {
                if (pressed_) {
                    const bool wasDragging = dragging_;
                    pressed_ = false;
                    dragging_ = false;
                    scrollArea_->viewport()->unsetCursor();
                    if (wasDragging) {
                        return true; // Consume release so drag does not trigger a tab click.
                    }
                }
                break;
            }
            case QEvent::Wheel: {
                auto* we = static_cast<QWheelEvent*>(event);
                const int delta = we->angleDelta().x() != 0 ? we->angleDelta().x() : we->angleDelta().y();
                auto* bar = scrollArea_->horizontalScrollBar();
                bar->setValue(bar->value() - delta / 2);
                return true;
            }
            default:
                break;
        }
        return QObject::eventFilter(obj, event);
    }

private:
    QScrollArea* scrollArea_ = nullptr;
    bool pressed_ = false;
    bool dragging_ = false;
    qreal pressGlobalX_ = 0.0;
    int startScrollVal_ = 0;
};

QIcon createBackArrowIcon() {
    constexpr int kSize = 48;
    QPixmap pix(kSize, kSize);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor("#374151"), 3.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    // Crisp left arrow (<-)
    p.drawLine(QPointF(34.0, 24.0), QPointF(14.0, 24.0));
    p.drawLine(QPointF(22.5, 15.0), QPointF(13.5, 24.0));
    p.drawLine(QPointF(22.5, 33.0), QPointF(13.5, 24.0));

    return QIcon(pix);
}

QWidget* makeShortNumberRow(QSpinBox* spin, QLabel*& unitOut, QWidget* parent) {
    auto* wrap = new QWidget(parent);
    wrap->setStyleSheet("background: transparent;");
    auto* lay = new QHBoxLayout(wrap);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);
    spin->setFixedWidth(92);
    spin->setFocusPolicy(Qt::StrongFocus);
    unitOut = new QLabel(wrap);
    unitOut->setStyleSheet("color: #4b5563; background: transparent;");
    lay->addWidget(spin);
    lay->addWidget(unitOut);
    lay->addStretch();
    return wrap;
}

std::vector<std::string> linesToVector(const QString& text) {
    std::vector<std::string> out;
    for (const QString& line : text.split('\n')) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty()) {
            out.push_back(trimmed.toStdString());
        }
    }
    return out;
}

QString vectorToLines(const std::vector<std::string>& items) {
    QStringList list;
    for (const auto& s : items) {
        list.append(QString::fromStdString(s));
    }
    return list.join('\n');
}

} // namespace

SettingsWindow::SettingsWindow(enforcement::PasteCoordinator& coordinator, QWidget* parent)
    : QWidget(parent), coordinator_(coordinator) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 18);
    root->setSpacing(14);

    // Top bar card aligned identically with Dashboard's top status card:
    // [← Back to Dashboard (38px tall, exact same position as Settings gear)] [Scrollable tabs]
    auto* topCard = new QFrame(this);
    topCard->setObjectName("CardFrame");
    auto* topBar = new QHBoxLayout(topCard);
    topBar->setContentsMargins(14, 12, 16, 12);
    topBar->setSpacing(12);

    backBtn_ = new QPushButton(topCard);
    backBtn_->setIcon(createBackArrowIcon());
    backBtn_->setIconSize(QSize(20, 20));
    backBtn_->setFixedSize(38, 38);
    backBtn_->setCursor(Qt::PointingHandCursor);
    backBtn_->setStyleSheet(
        "QPushButton { background-color: #f3f4f6; border: 1px solid #dce1e8; border-radius: 19px; padding: 0px; }"
        "QPushButton:hover { background-color: #e5e9f0; border-color: #bfc7d4; }"
        "QPushButton:pressed { background-color: #dce2ec; }");

    connect(backBtn_, &QPushButton::clicked, this, [this]() {
        if (autoSaveTimer_.isActive()) {
            autoSaveTimer_.stop();
            persistSettings();
        }
        emit closeRequested();
    });

    // Unified seamless pill tab strip (click-and-drag or wheel to scroll horizontally)
    tabScroll_ = new QScrollArea(topCard);
    tabScroll_->setObjectName("TabStripScroll");
    tabScroll_->setWidgetResizable(true);
    tabScroll_->setFrameShape(QFrame::NoFrame);
    tabScroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tabScroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tabScroll_->setFixedHeight(38);

    tabDragFilter_ = new HorizontalDragScrollFilter(tabScroll_);
    tabScroll_->viewport()->installEventFilter(tabDragFilter_);

    tabBarHost_ = new QWidget(tabScroll_);
    tabBarHost_->setObjectName("TabBarHost");
    tabBarHost_->installEventFilter(tabDragFilter_);
    auto* tabBarLay = new QHBoxLayout(tabBarHost_);
    tabBarLay->setContentsMargins(3, 2, 3, 2);
    tabBarLay->setSpacing(3);
    tabBarLay->addStretch();
    tabScroll_->setWidget(tabBarHost_);

    tabButtonsGroup_ = new QButtonGroup(this);
    tabButtonsGroup_->setExclusive(true);

    topBar->addWidget(backBtn_);
    topBar->addWidget(tabScroll_, 1);
    root->addWidget(topCard);

    auto* contentCard = new QFrame(this);
    contentCard->setObjectName("CardFrame");
    auto* cardLay = new QVBoxLayout(contentCard);
    cardLay->setContentsMargins(16, 16, 16, 16);

    pagesStack_ = new QStackedWidget(contentCard);
    cardLay->addWidget(pagesStack_);
    root->addWidget(contentCard, 1);

    buildGeneralTab();
    buildTrustedAppsTab();
    buildRulesTab();
    buildHistoryTab();
    buildDiagnosticsTab();

    if (!tabButtons_.empty()) {
        tabButtons_[0]->setChecked(true);
        pagesStack_->setCurrentIndex(0);
    }

    autoSaveTimer_.setSingleShot(true);
    autoSaveTimer_.setInterval(250);
    connect(&autoSaveTimer_, &QTimer::timeout, this, &SettingsWindow::persistSettings);

    // Wire instant auto-save for toggles/dropdowns and debounced auto-save for text/number edits
    connect(languageCombo_, &QComboBox::currentIndexChanged, this, &SettingsWindow::persistSettings);
    connect(protectionModeCombo_, &QComboBox::currentIndexChanged, this, &SettingsWindow::persistSettings);
    connect(startWithWindowsCheck_, &QCheckBox::toggled, this, &SettingsWindow::persistSettings);
    connect(startMonitoringCheck_, &QCheckBox::toggled, this, &SettingsWindow::persistSettings);
    connect(trayNotificationsCheck_, &QCheckBox::toggled, this, &SettingsWindow::persistSettings);
    connect(unknownIsExternalCheck_, &QCheckBox::toggled, this, &SettingsWindow::persistSettings);
    connect(warningActionCombo_, &QComboBox::currentIndexChanged, this, &SettingsWindow::persistSettings);
    connect(criticalActionCombo_, &QComboBox::currentIndexChanged, this, &SettingsWindow::persistSettings);
    connect(approvalTtlSpin_, &QSpinBox::valueChanged, this, &SettingsWindow::scheduleAutoSave);
    connect(maxTextKbSpin_, &QSpinBox::valueChanged, this, &SettingsWindow::scheduleAutoSave);

    connect(criticalPatternsEdit_, &QPlainTextEdit::textChanged, this, &SettingsWindow::scheduleAutoSave);
    connect(warningPatternsEdit_, &QPlainTextEdit::textChanged, this, &SettingsWindow::scheduleAutoSave);

    connect(historyEnabledCheck_, &QCheckBox::toggled, this, &SettingsWindow::persistSettings);
    connect(retentionCombo_, &QComboBox::currentIndexChanged, this, &SettingsWindow::persistSettings);

    retranslateUi();
    reloadFromCoordinator();
}

void SettingsWindow::addTabPage(QWidget* page) {
    const int idx = pagesStack_->addWidget(page);
    auto* btn = new QPushButton("", tabBarHost_);
    btn->setObjectName("NavTabButton");
    btn->setCheckable(true);
    btn->setCursor(Qt::PointingHandCursor);
    if (tabDragFilter_) {
        btn->installEventFilter(tabDragFilter_);
    }

    auto* lay = qobject_cast<QHBoxLayout*>(tabBarHost_->layout());
    if (lay && lay->count() > 0) {
        lay->insertWidget(lay->count() - 1, btn);
    }
    tabButtonsGroup_->addButton(btn, idx);
    tabButtons_.push_back(btn);

    connect(btn, &QPushButton::clicked, this, [this, idx]() {
        pagesStack_->setCurrentIndex(idx);
    });
}

void SettingsWindow::selectTab(int index) {
    if (index >= 0 && index < static_cast<int>(tabButtons_.size())) {
        tabButtons_[static_cast<std::size_t>(index)]->setChecked(true);
        pagesStack_->setCurrentIndex(index);
    }
    reloadFromCoordinator();
}

void SettingsWindow::buildGeneralTab() {
    auto* page = new QWidget(this);
    auto* form = new QFormLayout(page);

    auto* noWheel = new NoWheelFilter(page);

    languageLabel_ = new QLabel(page);
    languageCombo_ = new QComboBox(page);
    languageCombo_->addItem("English", "en");
    languageCombo_->addItem("Tiếng Việt", "vi");
    languageCombo_->addItem("한국어 (Korean)", "ko");
    languageCombo_->setFocusPolicy(Qt::StrongFocus);
    languageCombo_->installEventFilter(noWheel);

    protectionModeLabel_ = new QLabel(page);
    protectionModeCombo_ = new QComboBox(page);
    protectionModeCombo_->addItem("", static_cast<int>(policy::ProtectionMode::PasteGuard));
    protectionModeCombo_->addItem("", static_cast<int>(policy::ProtectionMode::CopyGuard));
    protectionModeCombo_->setFocusPolicy(Qt::StrongFocus);
    protectionModeCombo_->installEventFilter(noWheel);

    startWithWindowsCheck_ = new QCheckBox(page);
    startMonitoringCheck_ = new QCheckBox(page);
    trayNotificationsCheck_ = new QCheckBox(page);
    unknownIsExternalCheck_ = new QCheckBox(page);

    warnActionLabel_ = new QLabel(page);
    warningActionCombo_ = new QComboBox(page);
    warningActionCombo_->addItems({"", ""});
    warningActionCombo_->setFocusPolicy(Qt::StrongFocus);
    warningActionCombo_->installEventFilter(noWheel);

    critActionLabel_ = new QLabel(page);
    criticalActionCombo_ = new QComboBox(page);
    criticalActionCombo_->addItems({"", ""});
    criticalActionCombo_->setFocusPolicy(Qt::StrongFocus);
    criticalActionCombo_->installEventFilter(noWheel);

    ttlLabel_ = new QLabel(page);
    approvalTtlSpin_ = new QSpinBox(page);
    approvalTtlSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    approvalTtlSpin_->setRange(1, 120);
    approvalTtlSpin_->setSingleStep(1);
    approvalTtlSpin_->installEventFilter(noWheel);

    maxTextLabel_ = new QLabel(page);
    maxTextKbSpin_ = new QSpinBox(page);
    maxTextKbSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    maxTextKbSpin_->setRange(1, 16);
    maxTextKbSpin_->setSingleStep(1);
    maxTextKbSpin_->installEventFilter(noWheel);

    form->addRow(languageLabel_, languageCombo_);
    form->addRow(protectionModeLabel_, protectionModeCombo_);
    form->addRow(startWithWindowsCheck_);
    form->addRow(startMonitoringCheck_);
    form->addRow(trayNotificationsCheck_);
    form->addRow(unknownIsExternalCheck_);
    form->addRow(warnActionLabel_, warningActionCombo_);
    form->addRow(critActionLabel_, criticalActionCombo_);
    form->addRow(ttlLabel_, makeShortNumberRow(approvalTtlSpin_, ttlUnitLabel_, page));
    form->addRow(maxTextLabel_, makeShortNumberRow(maxTextKbSpin_, maxTextUnitLabel_, page));

    addTabPage(page);
}

void SettingsWindow::buildTrustedAppsTab() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    trustedWarnLabel_ = new QLabel(page);
    trustedWarnLabel_->setWordWrap(true);
    trustedWarnLabel_->setStyleSheet("background-color: #fff3cd; color: #664d03; padding: 8px; border-radius: 4px;");
    layout->addWidget(trustedWarnLabel_);

    trustedAppsTable_ = new QTableWidget(0, 4, page);
    trustedAppsTable_->verticalHeader()->setVisible(false);
    trustedAppsTable_->verticalHeader()->setDefaultSectionSize(38);
    trustedAppsTable_->setShowGrid(false);
    trustedAppsTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    trustedAppsTable_->horizontalHeader()->setStretchLastSection(true);
    trustedAppsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    trustedAppsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(trustedAppsTable_);

    auto* btnRow = new QHBoxLayout();
    addTrustedBtn_ = new QPushButton(page);
    removeTrustedBtn_ = new QPushButton(page);
    btnRow->addWidget(addTrustedBtn_);
    btnRow->addWidget(removeTrustedBtn_);
    btnRow->addStretch();
    layout->addLayout(btnRow);

    connect(addTrustedBtn_, &QPushButton::clicked, this, &SettingsWindow::onAddTrustedAppClicked);
    connect(removeTrustedBtn_, &QPushButton::clicked, this, &SettingsWindow::onRemoveTrustedAppClicked);

    addTabPage(page);
}

void SettingsWindow::buildRulesTab() {
    auto* outerPage = new QWidget(this);
    auto* outerLay = new QVBoxLayout(outerPage);
    outerLay->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new QScrollArea(outerPage);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto* content = new QWidget(scroll);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(2, 2, 6, 4);
    layout->setSpacing(12);

    auto buildSectionCard = [&](bool isCritical,
                                const std::vector<std::string>& ruleIds,
                                QLabel*& badgeOut,
                                QLabel*& descOut,
                                QLabel*& patternsLabelOut,
                                QPlainTextEdit*& patternsEditOut) {
        auto* card = new QFrame(content);
        card->setStyleSheet(isCritical
            ? "QFrame { background-color: #ffffff; border: 1px solid #fecaca; border-radius: 10px; }"
            : "QFrame { background-color: #ffffff; border: 1px solid #fde68a; border-radius: 10px; }");
        auto* cardLay = new QVBoxLayout(card);
        cardLay->setContentsMargins(14, 12, 14, 14);
        cardLay->setSpacing(10);

        auto* headerRow = new QHBoxLayout();
        headerRow->setSpacing(10);

        badgeOut = new QLabel(card);
        badgeOut->setStyleSheet(isCritical
            ? "background-color: #fee2e2; color: #b91c1c; font-weight: 700; font-size: 12px; padding: 3px 10px; border-radius: 10px; border: none;"
            : "background-color: #fef3c7; color: #b45309; font-weight: 700; font-size: 12px; padding: 3px 10px; border-radius: 10px; border: none;");

        descOut = new QLabel(card);
        descOut->setWordWrap(true);
        descOut->setStyleSheet("color: #64748b; font-size: 12px; border: none; background: transparent;");

        headerRow->addWidget(badgeOut, 0);
        headerRow->addWidget(descOut, 1);
        cardLay->addLayout(headerRow);

        auto* grid = new QGridLayout();
        grid->setHorizontalSpacing(18);
        grid->setVerticalSpacing(8);
        for (std::size_t i = 0; i < ruleIds.size(); ++i) {
            auto* cb = new QCheckBox(card);
            cb->setStyleSheet("border: none; background: transparent;");
            connect(cb, &QCheckBox::toggled, this, &SettingsWindow::persistSettings);
            ruleCheckboxes_[ruleIds[i]] = cb;
            grid->addWidget(cb, static_cast<int>(i / 2), static_cast<int>(i % 2));
        }
        cardLay->addLayout(grid);

        patternsLabelOut = new QLabel(card);
        patternsLabelOut->setStyleSheet("color: #1e293b; font-weight: 600; font-size: 12px; border: none; background: transparent; margin-top: 2px;");
        cardLay->addWidget(patternsLabelOut);

        patternsEditOut = new QPlainTextEdit(card);
        patternsEditOut->setMaximumHeight(86);
        patternsEditOut->setMinimumHeight(68);
        patternsEditOut->setStyleSheet(
            "QPlainTextEdit { background-color: #f8fafc; border: 1px solid #cbd5e1; border-radius: 6px; padding: 6px; color: #0f172a; }"
            "QPlainTextEdit:focus { border: 1px solid #2563eb; background-color: #ffffff; }");
        cardLay->addWidget(patternsEditOut);

        layout->addWidget(card);
    };

    buildSectionCard(
        true,
        {
            "SECRET_PRIVATE_KEY",
            "SSH_PRIVATE_KEY",
            "DATABASE_CONNECTION_STRING",
            "SECRET_CLOUD_CREDENTIAL",
            "SECRET_BEARER_TOKEN",
            "SECRET_GENERIC_API_KEY",
            "SECRET_PASSWORD_ASSIGNMENT"
        },
        critSectionBadge_,
        critSectionDesc_,
        critPatternsLabel_,
        criticalPatternsEdit_);

    buildSectionCard(
        false,
        {
            "SECRET_JWT",
            "PERSONAL_DATA_EMAIL",
            "PERSONAL_DATA_PHONE"
        },
        warnSectionBadge_,
        warnSectionDesc_,
        warnPatternsLabel_,
        warningPatternsEdit_);

    layout->addStretch(1);
    scroll->setWidget(content);
    outerLay->addWidget(scroll);

    addTabPage(outerPage);
}

void SettingsWindow::buildHistoryTab() {
    auto* page = new QWidget(this);
    auto* form = new QFormLayout(page);

    historyEnabledCheck_ = new QCheckBox(page);
    retentionLabel_ = new QLabel(page);
    retentionCombo_ = new QComboBox(page);
    retentionCombo_->addItem("", 7);
    retentionCombo_->addItem("", 30);
    retentionCombo_->addItem("", 90);
    retentionCombo_->addItem("", 0);

    privacyNoteLabel_ = new QLabel(page);
    privacyNoteLabel_->setWordWrap(true);

    clearHistoryBtn_ = new QPushButton(page);
    connect(clearHistoryBtn_, &QPushButton::clicked, this, &SettingsWindow::onClearHistoryClicked);

    form->addRow(historyEnabledCheck_);
    form->addRow(retentionLabel_, retentionCombo_);
    form->addRow(privacyNoteLabel_);
    form->addRow(clearHistoryBtn_);

    addTabPage(page);
}

void SettingsWindow::buildDiagnosticsTab() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    diagStatusLabel_ = new QLabel(page);
    diagStatusLabel_->setWordWrap(true);
    layout->addWidget(diagStatusLabel_);

    diagLimitsLabel_ = new QLabel(page);
    diagLimitsLabel_->setWordWrap(true);
    diagLimitsLabel_->setStyleSheet("color: #444444; padding: 6px; background: #f3f4f6; border-radius: 4px;");
    layout->addWidget(diagLimitsLabel_);

    diagSandboxLabel_ = new QLabel(page);
    layout->addWidget(diagSandboxLabel_);

    testInputEdit_ = new QPlainTextEdit(page);
    testInputEdit_->setMaximumHeight(90);
    layout->addWidget(testInputEdit_);

    runTestBtn_ = new QPushButton(page);
    connect(runTestBtn_, &QPushButton::clicked, this, &SettingsWindow::onRunLocalTestClicked);
    layout->addWidget(runTestBtn_);

    testOutputEdit_ = new QPlainTextEdit(page);
    testOutputEdit_->setReadOnly(true);
    layout->addWidget(testOutputEdit_);

    addTabPage(page);
}

void SettingsWindow::retranslateUi() {
    backBtn_->setToolTip(I18n::tr("settings.back_btn"));
    backBtn_->setAccessibleName(I18n::tr("settings.back_btn"));

    if (tabButtons_.size() >= 5) {
        tabButtons_[0]->setText(I18n::tr("settings.tab_general"));
        tabButtons_[1]->setText(I18n::tr("settings.tab_trusted"));
        tabButtons_[2]->setText(I18n::tr("settings.tab_rules"));
        tabButtons_[3]->setText(I18n::tr("settings.tab_history"));
        tabButtons_[4]->setText(I18n::tr("settings.tab_diag"));
    }

    languageLabel_->setText(I18n::tr("settings.lang_label"));
    protectionModeLabel_->setText(I18n::tr("settings.protection_mode"));
    protectionModeCombo_->setItemText(0, I18n::tr("mode.paste"));
    protectionModeCombo_->setItemText(1, I18n::tr("mode.copy"));
    startWithWindowsCheck_->setText(I18n::tr("settings.start_win"));
    startMonitoringCheck_->setText(I18n::tr("settings.start_mon"));
    trayNotificationsCheck_->setText(I18n::tr("settings.tray_notif"));
    unknownIsExternalCheck_->setText(I18n::tr("settings.unknown_ext"));
    warnActionLabel_->setText(I18n::tr("settings.warn_action"));
    warningActionCombo_->setItemText(0, I18n::tr("settings.act_confirm"));
    warningActionCombo_->setItemText(1, I18n::tr("settings.act_allow"));
    critActionLabel_->setText(I18n::tr("settings.crit_action"));
    criticalActionCombo_->setItemText(0, I18n::tr("settings.act_confirm_prom"));
    criticalActionCombo_->setItemText(1, I18n::tr("settings.act_allow"));
    ttlLabel_->setText(I18n::tr("settings.ttl_label"));
    ttlUnitLabel_->setText(I18n::tr("unit.seconds"));
    maxTextLabel_->setText(I18n::tr("settings.max_text"));
    maxTextUnitLabel_->setText(I18n::tr("unit.mb"));

    trustedWarnLabel_->setText(I18n::tr("settings.trusted_warn"));
    trustedAppsTable_->setHorizontalHeaderLabels({
        I18n::tr("settings.col_enabled"),
        I18n::tr("settings.col_display"),
        I18n::tr("settings.col_exepath"),
        I18n::tr("settings.col_note")
    });
    addTrustedBtn_->setText(I18n::tr("settings.trusted_add"));
    removeTrustedBtn_->setText(I18n::tr("settings.trusted_remove"));

    critSectionBadge_->setText(I18n::tr("severity.critical"));
    critSectionDesc_->setText(I18n::tr("settings.crit_section_desc"));
    critPatternsLabel_->setText(I18n::tr("settings.crit_patterns_label"));
    criticalPatternsEdit_->setPlaceholderText(I18n::tr("settings.crit_patterns_placeholder"));

    warnSectionBadge_->setText(I18n::tr("severity.warning"));
    warnSectionDesc_->setText(I18n::tr("settings.warn_section_desc"));
    warnPatternsLabel_->setText(I18n::tr("settings.warn_patterns_label"));
    warningPatternsEdit_->setPlaceholderText(I18n::tr("settings.warn_patterns_placeholder"));

    for (const auto& [ruleId, cb] : ruleCheckboxes_) {
        if (!cb) continue;
        cb->setText(I18n::trKey("rule.name." + ruleId, ruleId));
        cb->setToolTip(I18n::trKey("rule.desc." + ruleId, ruleId));
    }

    historyEnabledCheck_->setText(I18n::tr("settings.hist_enable"));
    retentionLabel_->setText(I18n::tr("settings.hist_retention"));
    retentionCombo_->setItemText(0, I18n::tr("settings.ret_7"));
    retentionCombo_->setItemText(1, I18n::tr("settings.ret_30"));
    retentionCombo_->setItemText(2, I18n::tr("settings.ret_90"));
    retentionCombo_->setItemText(3, I18n::tr("settings.ret_0"));
    privacyNoteLabel_->setText(I18n::tr("settings.privacy_note"));
    clearHistoryBtn_->setText(I18n::tr("settings.hist_clear_now"));

    diagLimitsLabel_->setText(I18n::tr("settings.diag_limits"));
    diagSandboxLabel_->setText(I18n::tr("settings.diag_sandbox"));
    testInputEdit_->setPlaceholderText(I18n::tr("settings.diag_placeholder"));
    runTestBtn_->setText(I18n::tr("settings.diag_run"));
}

void SettingsWindow::reloadFromCoordinator() {
    loading_ = true;
    autoSaveTimer_.stop();
    const policy::AppSettings s = coordinator_.settings();

    const int langIdx = languageCombo_->findData(QString::fromStdString(s.language));
    languageCombo_->setCurrentIndex(langIdx >= 0 ? langIdx : 0);
    protectionModeCombo_->setCurrentIndex(s.protectionMode == policy::ProtectionMode::CopyGuard ? 1 : 0);

    startWithWindowsCheck_->setChecked(s.startWithWindows);
    startMonitoringCheck_->setChecked(s.startMonitoring);
    trayNotificationsCheck_->setChecked(s.showTrayNotifications);
    unknownIsExternalCheck_->setChecked(s.unknownDestinationIsExternal);

    warningActionCombo_->setCurrentIndex(s.warningAction == policy::PolicyAction::Confirm ? 0 : 1);
    criticalActionCombo_->setCurrentIndex(s.criticalAction == policy::PolicyAction::Confirm ? 0 : 1);
    approvalTtlSpin_->setValue(std::clamp(s.approvalTtlMs / 1000, 1, 120));
    maxTextKbSpin_->setValue(std::clamp(static_cast<int>(s.maxTextBytes / (1024 * 1024)), 1, 16));

    criticalPatternsEdit_->setPlainText(vectorToLines(s.ruleConfig.criticalPatterns));
    warningPatternsEdit_->setPlainText(vectorToLines(s.ruleConfig.warningPatterns));

    historyEnabledCheck_->setChecked(s.historyEnabled);
    const int idx = retentionCombo_->findData(s.retentionDays);
    retentionCombo_->setCurrentIndex(idx >= 0 ? idx : 1);

    for (const auto& [ruleId, cb] : ruleCheckboxes_) {
        if (cb) {
            cb->setChecked(s.ruleConfig.isRuleEnabled(ruleId, true));
        }
    }

    refreshTrustedAppsTable();

    const QString locStatus =
        coordinator_.status() == enforcement::GuardStatus::Monitoring
            ? (coordinator_.protectionMode() == policy::ProtectionMode::CopyGuard
                   ? I18n::tr("status.detail_monitoring_copy")
                   : I18n::tr("status.detail_monitoring_paste"))
        : coordinator_.status() == enforcement::GuardStatus::Degraded ? I18n::tr("status.detail_degraded")
        : coordinator_.status() == enforcement::GuardStatus::Error    ? I18n::tr("status.detail_error")
                                                                       : I18n::tr("status.detail_paused");
    diagStatusLabel_->setText(
        I18n::tr("diag.status_html")
            .arg(locStatus.toHtmlEscaped(),
                 coordinator_.isHookAvailable() ? I18n::tr("diag.hook_active") : I18n::tr("diag.hook_unavailable"),
                 QString::fromStdWString(storage::Database::defaultDatabasePath().wstring()).toHtmlEscaped()));
    loading_ = false;
}

void SettingsWindow::refreshTrustedAppsTable() {
    const auto apps = coordinator_.trustedApps();
    trustedAppsTable_->setRowCount(static_cast<int>(apps.size()));

    for (int i = 0; i < static_cast<int>(apps.size()); ++i) {
        const auto& app = apps[static_cast<std::size_t>(i)];
        auto* check = new QCheckBox(trustedAppsTable_);
        check->setChecked(app.enabled);
        const std::wstring normPath = app.normalizedPath;
        connect(check, &QCheckBox::toggled, this, [this, normPath](bool checked) {
            coordinator_.setTrustedAppEnabled(normPath, checked);
        });
        trustedAppsTable_->setCellWidget(i, 0, check);

        auto* nameItem = new QTableWidgetItem(QString::fromStdString(app.displayName));
        nameItem->setData(Qt::UserRole, QString::fromStdWString(app.normalizedPath));
        trustedAppsTable_->setItem(i, 1, nameItem);
        trustedAppsTable_->setItem(i, 2, new QTableWidgetItem(QString::fromStdWString(app.executablePath)));
        trustedAppsTable_->setItem(i, 3, new QTableWidgetItem(QString::fromStdString(app.note)));
    }
}

void SettingsWindow::onAddTrustedAppClicked() {
    const QString exe = QFileDialog::getOpenFileName(
        this,
        I18n::tr("settings.trusted_add"),
        "C:/Program Files",
        "Executables (*.exe)");
    if (exe.isEmpty()) {
        return;
    }

    const std::wstring widePath = QDir::toNativeSeparators(exe).toStdWString();
    const std::wstring normPath = platform::win::ForegroundProcessResolver::normalizeExecutablePath(widePath);
    if (policy::TrustedAppStore::isWritableTempPath(normPath)) {
        const auto res = QMessageBox::warning(
            this,
            I18n::tr("confirm.trust_title"),
            I18n::tr("confirm.trust_temp_warn"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (res != QMessageBox::Yes) {
            return;
        }
    }

    coordinator_.addTrustedApp(widePath, {}, "Added via Settings");
    refreshTrustedAppsTable();
}

void SettingsWindow::onRemoveTrustedAppClicked() {
    const int row = trustedAppsTable_->currentRow();
    if (row < 0) return;
    auto* item = trustedAppsTable_->item(row, 1);
    if (!item) return;
    const std::wstring normPath = item->data(Qt::UserRole).toString().toStdWString();
    coordinator_.removeTrustedApp(normPath);
    refreshTrustedAppsTable();
}

void SettingsWindow::onClearHistoryClicked() {
    const auto reply = QMessageBox::question(
        this,
        I18n::tr("hist.clear_title"),
        I18n::tr("hist.clear_confirm"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (reply == QMessageBox::Yes) {
        coordinator_.eventRepository().clearHistory();
    }
}

void SettingsWindow::onRunLocalTestClicked() {
    const std::string sample = testInputEdit_->toPlainText().toStdString();
    const ClipboardSnapshot snap = coordinator_.analyzeSampleText(sample);

    const QString riskStr =
        snap.riskLevel == RiskLevel::Critical ? I18n::tr("severity.critical") :
        snap.riskLevel == RiskLevel::Warning  ? I18n::tr("severity.warning") :
        snap.riskLevel == RiskLevel::Safe     ? I18n::tr("risk.safe_short") : I18n::tr("risk.unsupported");

    QString out;
    out += QString("%1 : %2\n").arg(I18n::tr("diag.out_risk"), riskStr);
    out += QString("%1 : %2\n").arg(I18n::tr("diag.out_findings")).arg(snap.findings.size());
    for (const auto& f : snap.findings) {
        const QString sevStr = (f.severity == FindingSeverity::Critical)
            ? I18n::tr("severity.critical")
            : I18n::tr("severity.warning");
        const QString descStr = I18n::trKey("rule.desc." + f.ruleId, f.displayMessage);
        out += QString("  - [%1] %2: %3 (%4)\n")
                   .arg(sevStr, QString::fromStdString(f.ruleId), descStr, QString::fromStdString(f.redactedPreview));
    }
    testOutputEdit_->setPlainText(out);
}

void SettingsWindow::applyWindowsAutoStart(bool enabled) {
    QSettings runKey(
        "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",
        QSettings::NativeFormat);
    const QString appKey = QString::fromLatin1(constants::kAppName);
    if (enabled) {
        wchar_t exePath[MAX_PATH] = {};
        if (::GetModuleFileNameW(nullptr, exePath, MAX_PATH) > 0) {
            runKey.setValue(appKey, QString("\"%1\"").arg(QString::fromWCharArray(exePath)));
        }
    } else {
        runKey.remove(appKey);
    }
}

void SettingsWindow::scheduleAutoSave() {
    if (loading_) {
        return;
    }
    autoSaveTimer_.start();
}

void SettingsWindow::persistSettings() {
    if (loading_) {
        return;
    }
    autoSaveTimer_.stop();

    policy::AppSettings s = coordinator_.settings();

    const auto prevLang = s.language;
    const auto prevMode = s.protectionMode;
    s.language = languageCombo_->currentData().toString().toStdString();
    s.protectionMode = static_cast<policy::ProtectionMode>(protectionModeCombo_->currentData().toInt());
    s.startWithWindows = startWithWindowsCheck_->isChecked();
    s.startMonitoring = startMonitoringCheck_->isChecked();
    s.showTrayNotifications = trayNotificationsCheck_->isChecked();
    s.unknownDestinationIsExternal = unknownIsExternalCheck_->isChecked();

    s.warningAction = (warningActionCombo_->currentIndex() == 0) ? policy::PolicyAction::Confirm : policy::PolicyAction::Allow;
    s.criticalAction = (criticalActionCombo_->currentIndex() == 0) ? policy::PolicyAction::Confirm : policy::PolicyAction::Allow;
    s.approvalTtlMs = approvalTtlSpin_->value() * 1000;
    s.maxTextBytes = static_cast<std::size_t>(maxTextKbSpin_->value()) * 1024 * 1024;

    s.ruleConfig.criticalPatterns = linesToVector(criticalPatternsEdit_->toPlainText());
    s.ruleConfig.warningPatterns = linesToVector(warningPatternsEdit_->toPlainText());

    for (const auto& [ruleId, cb] : ruleCheckboxes_) {
        if (cb) {
            s.ruleConfig.ruleEnabled[ruleId] = cb->isChecked();
        }
    }
    s.ruleConfig.ruleEnabled["CUSTOM_CRITICAL_PATTERN"] = true;
    s.ruleConfig.ruleEnabled["CUSTOM_WARNING_PATTERN"] = true;

    s.historyEnabled = historyEnabledCheck_->isChecked();
    s.retentionDays = retentionCombo_->currentData().toInt();
    s.storeRawClipboard = false;

    if (coordinator_.updateSettings(s)) {
        applyWindowsAutoStart(s.startWithWindows);
        if (prevLang != s.language) {
            I18n::setLanguageCode(s.language);
            retranslateUi();
            reloadFromCoordinator();
            emit languageChanged();
        }
        if (prevMode != policy::ProtectionMode::CopyGuard &&
            s.protectionMode == policy::ProtectionMode::CopyGuard) {
            const int maxMb = std::max(1, static_cast<int>(s.maxTextBytes / (1024 * 1024)));
            QMessageBox::information(
                this,
                I18n::tr("mode.copy_notice_title"),
                I18n::tr("mode.copy_notice_body").arg(maxMb));
        }
    }
}

} // namespace csg::ui
