#include "ui/SettingsWindow.h"

#include "analysis/RuleEngine.h"
#include "common/Constants.h"
#include "platform/windows/ForegroundProcessResolver.h"
#include "policy/TrustedAppStore.h"
#include "storage/Database.h"
#include "ui/I18n.h"

#include <Windows.h>

#include <QAbstractSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QSettings>
#include <QVBoxLayout>

namespace csg::ui {

namespace {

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
    : QDialog(parent), coordinator_(coordinator) {
    setWindowIcon(I18n::createAppIcon());
    resize(920, 620);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(18, 14, 18, 16);
    root->setSpacing(10);

    // Horizontally scrollable flat tab bar (zero < > scroller buttons)
    tabScroll_ = new QScrollArea(this);
    tabScroll_->setObjectName("TabStripScroll");
    tabScroll_->setWidgetResizable(true);
    tabScroll_->setFrameShape(QFrame::NoFrame);
    tabScroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tabScroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    tabScroll_->setFixedHeight(44);

    tabBarHost_ = new QWidget(tabScroll_);
    tabBarHost_->setStyleSheet("background: transparent;");
    auto* tabBarLay = new QHBoxLayout(tabBarHost_);
    tabBarLay->setContentsMargins(0, 0, 0, 0);
    tabBarLay->setSpacing(4);
    tabBarLay->addStretch();
    tabScroll_->setWidget(tabBarHost_);

    tabButtonsGroup_ = new QButtonGroup(this);
    tabButtonsGroup_->setExclusive(true);

    root->addWidget(tabScroll_);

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
    buildDomainsTab();
    buildHistoryTab();
    buildDiagnosticsTab();

    if (!tabButtons_.empty()) {
        tabButtons_[0]->setChecked(true);
        pagesStack_->setCurrentIndex(0);
    }

    buttonBox_ = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    connect(buttonBox_, &QDialogButtonBox::accepted, this, &SettingsWindow::onSaveClicked);
    connect(buttonBox_, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttonBox_);

    retranslateUi();
    reloadFromCoordinator();
}

void SettingsWindow::addTabPage(QWidget* page) {
    const int idx = pagesStack_->addWidget(page);
    auto* btn = new QPushButton("", tabBarHost_);
    btn->setObjectName("NavTabButton");
    btn->setCheckable(true);
    btn->setCursor(Qt::PointingHandCursor);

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

void SettingsWindow::openTab(int index) {
    if (index >= 0 && index < static_cast<int>(tabButtons_.size())) {
        tabButtons_[static_cast<std::size_t>(index)]->setChecked(true);
        pagesStack_->setCurrentIndex(index);
    }
    reloadFromCoordinator();
    show();
    raise();
    activateWindow();
}

void SettingsWindow::buildGeneralTab() {
    auto* page = new QWidget(this);
    auto* form = new QFormLayout(page);

    languageLabel_ = new QLabel(page);
    languageCombo_ = new QComboBox(page);
    languageCombo_->addItem("English", "en");
    languageCombo_->addItem("Tiếng Việt", "vi");
    languageCombo_->addItem("한국어 (Korean)", "ko");

    startWithWindowsCheck_ = new QCheckBox(page);
    startMonitoringCheck_ = new QCheckBox(page);
    trayNotificationsCheck_ = new QCheckBox(page);
    unknownIsExternalCheck_ = new QCheckBox(page);

    warnActionLabel_ = new QLabel(page);
    warningActionCombo_ = new QComboBox(page);
    warningActionCombo_->addItems({"", ""});

    critActionLabel_ = new QLabel(page);
    criticalActionCombo_ = new QComboBox(page);
    criticalActionCombo_->addItems({"", ""});

    ttlLabel_ = new QLabel(page);
    approvalTtlSpin_ = new QSpinBox(page);
    approvalTtlSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    approvalTtlSpin_->setRange(1000, 120000);
    approvalTtlSpin_->setSingleStep(1000);
    approvalTtlSpin_->setSuffix(" ms");

    maxTextLabel_ = new QLabel(page);
    maxTextKbSpin_ = new QSpinBox(page);
    maxTextKbSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    maxTextKbSpin_->setRange(64, 16384);
    maxTextKbSpin_->setSingleStep(128);
    maxTextKbSpin_->setSuffix(" KiB");

    safeMaxLabel_ = new QLabel(page);
    safeMaxScoreSpin_ = new QSpinBox(page);
    safeMaxScoreSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    safeMaxScoreSpin_->setRange(0, 89);

    warnMaxLabel_ = new QLabel(page);
    warningMaxScoreSpin_ = new QSpinBox(page);
    warningMaxScoreSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    warningMaxScoreSpin_->setRange(10, 99);

    form->addRow(languageLabel_, languageCombo_);
    form->addRow(startWithWindowsCheck_);
    form->addRow(startMonitoringCheck_);
    form->addRow(trayNotificationsCheck_);
    form->addRow(unknownIsExternalCheck_);
    form->addRow(warnActionLabel_, warningActionCombo_);
    form->addRow(critActionLabel_, criticalActionCombo_);
    form->addRow(ttlLabel_, approvalTtlSpin_);
    form->addRow(maxTextLabel_, maxTextKbSpin_);
    form->addRow(safeMaxLabel_, safeMaxScoreSpin_);
    form->addRow(warnMaxLabel_, warningMaxScoreSpin_);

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
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    rulesTable_ = new QTableWidget(0, 4, page);
    rulesTable_->verticalHeader()->setVisible(false);
    rulesTable_->verticalHeader()->setDefaultSectionSize(42);
    rulesTable_->setShowGrid(false);
    rulesTable_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    rulesTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    rulesTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    rulesTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    rulesTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    rulesTable_->setColumnWidth(0, 52);
    rulesTable_->setColumnWidth(2, 132);
    rulesTable_->setSelectionMode(QAbstractItemView::NoSelection);
    rulesTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(rulesTable_);

    addTabPage(page);
}

void SettingsWindow::buildDomainsTab() {
    auto* page = new QWidget(this);
    auto* form = new QFormLayout(page);
    form->setSpacing(12);

    dnsSuffixesLabel_ = new QLabel(page);
    dnsSuffixesEdit_ = new QPlainTextEdit(page);
    dnsSuffixesEdit_->setMaximumHeight(85);

    internalDomainsLabel_ = new QLabel(page);
    internalDomainsEdit_ = new QPlainTextEdit(page);
    internalDomainsEdit_->setMaximumHeight(85);

    confidentialSeverityLabel_ = new QLabel(page);
    confidentialSeverityCombo_ = new QComboBox(page);
    confidentialSeverityCombo_->addItems({"", ""});
    confidentialSeverityCombo_->setMinimumWidth(160);

    confidentialMarkersLabel_ = new QLabel(page);
    confidentialMarkersEdit_ = new QPlainTextEdit(page);
    confidentialMarkersEdit_->setMaximumHeight(90);

    repoPathsLabel_ = new QLabel(page);
    repoPathsEdit_ = new QPlainTextEdit(page);
    repoPathsEdit_->setMaximumHeight(85);

    form->addRow(dnsSuffixesLabel_, dnsSuffixesEdit_);
    form->addRow(internalDomainsLabel_, internalDomainsEdit_);
    form->addRow(confidentialSeverityLabel_, confidentialSeverityCombo_);
    form->addRow(confidentialMarkersLabel_, confidentialMarkersEdit_);
    form->addRow(repoPathsLabel_, repoPathsEdit_);

    addTabPage(page);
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
    setWindowTitle(I18n::tr("settings.title"));

    if (tabButtons_.size() >= 6) {
        tabButtons_[0]->setText(I18n::tr("settings.tab_general"));
        tabButtons_[1]->setText(I18n::tr("settings.tab_trusted"));
        tabButtons_[2]->setText(I18n::tr("settings.tab_rules"));
        tabButtons_[3]->setText(I18n::tr("settings.tab_domains"));
        tabButtons_[4]->setText(I18n::tr("settings.tab_history"));
        tabButtons_[5]->setText(I18n::tr("settings.tab_diag"));
    }

    languageLabel_->setText(I18n::tr("settings.lang_label"));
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
    maxTextLabel_->setText(I18n::tr("settings.max_text"));
    safeMaxLabel_->setText(I18n::tr("settings.safe_max"));
    warnMaxLabel_->setText(I18n::tr("settings.warn_max"));

    trustedWarnLabel_->setText(I18n::tr("settings.trusted_warn"));
    trustedAppsTable_->setHorizontalHeaderLabels({
        I18n::tr("settings.col_enabled"),
        I18n::tr("settings.col_display"),
        I18n::tr("settings.col_exepath"),
        I18n::tr("settings.col_note")
    });
    addTrustedBtn_->setText(I18n::tr("settings.trusted_add"));
    removeTrustedBtn_->setText(I18n::tr("settings.trusted_remove"));

    rulesTable_->setHorizontalHeaderLabels({
        I18n::tr("settings.col_enabled"),
        I18n::tr("settings.col_ruleid"),
        I18n::tr("settings.col_severity"),
        I18n::tr("settings.col_desc")
    });

    dnsSuffixesLabel_->setText(I18n::tr("settings.dns_suffixes"));
    internalDomainsLabel_->setText(I18n::tr("settings.int_domains"));
    confidentialSeverityLabel_->setText(I18n::tr("settings.conf_severity"));
    confidentialSeverityCombo_->setItemText(0, I18n::tr("severity.warning"));
    confidentialSeverityCombo_->setItemText(1, I18n::tr("severity.critical"));
    confidentialMarkersLabel_->setText(I18n::tr("settings.conf_markers"));
    repoPathsLabel_->setText(I18n::tr("settings.repo_paths"));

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

    if (auto* saveBtn = buttonBox_->button(QDialogButtonBox::Save)) {
        saveBtn->setObjectName("PrimaryButton");
        saveBtn->setText(I18n::tr("settings.save_btn"));
    }
    if (auto* cancelBtn = buttonBox_->button(QDialogButtonBox::Cancel)) {
        cancelBtn->setText(I18n::tr("settings.cancel_btn"));
    }
}

void SettingsWindow::reloadFromCoordinator() {
    const policy::AppSettings s = coordinator_.settings();

    const int langIdx = languageCombo_->findData(QString::fromStdString(s.language));
    languageCombo_->setCurrentIndex(langIdx >= 0 ? langIdx : 0);

    startWithWindowsCheck_->setChecked(s.startWithWindows);
    startMonitoringCheck_->setChecked(s.startMonitoring);
    trayNotificationsCheck_->setChecked(s.showTrayNotifications);
    unknownIsExternalCheck_->setChecked(s.unknownDestinationIsExternal);

    warningActionCombo_->setCurrentIndex(s.warningAction == policy::PolicyAction::Confirm ? 0 : 1);
    criticalActionCombo_->setCurrentIndex(s.criticalAction == policy::PolicyAction::Confirm ? 0 : 1);
    approvalTtlSpin_->setValue(s.approvalTtlMs);
    maxTextKbSpin_->setValue(static_cast<int>(s.maxTextBytes / 1024));
    safeMaxScoreSpin_->setValue(s.safeMaxScore);
    warningMaxScoreSpin_->setValue(s.warningMaxScore);

    dnsSuffixesEdit_->setPlainText(vectorToLines(s.ruleConfig.internalDnsSuffixes));
    internalDomainsEdit_->setPlainText(vectorToLines(s.ruleConfig.internalDomains));
    const auto markerSev = s.ruleConfig.effectiveSeverity("SOURCE_CONFIDENTIAL_MARKER", FindingSeverity::Warning);
    confidentialSeverityCombo_->setCurrentIndex(markerSev == FindingSeverity::Critical ? 1 : 0);
    confidentialMarkersEdit_->setPlainText(vectorToLines(s.ruleConfig.confidentialMarkers));
    repoPathsEdit_->setPlainText(vectorToLines(s.ruleConfig.codeRepositoryPaths));

    historyEnabledCheck_->setChecked(s.historyEnabled);
    const int idx = retentionCombo_->findData(s.retentionDays);
    retentionCombo_->setCurrentIndex(idx >= 0 ? idx : 1);

    const auto& catalog = analysis::RuleEngine::defaultCatalog();
    rulesTable_->setRowCount(static_cast<int>(catalog.size()));
    for (int i = 0; i < static_cast<int>(catalog.size()); ++i) {
        const auto& rule = catalog[static_cast<std::size_t>(i)];

        auto* checkWrap = new QWidget(rulesTable_);
        checkWrap->setStyleSheet("background: transparent;");
        auto* checkLay = new QHBoxLayout(checkWrap);
        checkLay->setContentsMargins(0, 0, 0, 0);
        checkLay->setAlignment(Qt::AlignCenter);
        auto* enCheck = new QCheckBox(checkWrap);
        enCheck->setChecked(s.ruleConfig.isRuleEnabled(rule.ruleId, rule.enabledByDefault));
        checkLay->addWidget(enCheck);
        rulesTable_->setCellWidget(i, 0, checkWrap);

        rulesTable_->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(rule.ruleId)));

        auto* comboWrap = new QWidget(rulesTable_);
        comboWrap->setStyleSheet("background: transparent;");
        auto* comboLay = new QHBoxLayout(comboWrap);
        comboLay->setContentsMargins(4, 4, 4, 4);
        auto* sevCombo = new QComboBox(comboWrap);
        sevCombo->addItems({I18n::tr("severity.warning"), I18n::tr("severity.critical")});
        sevCombo->setMinimumHeight(26);
        sevCombo->setMinimumWidth(112);
        const auto effSev = s.ruleConfig.effectiveSeverity(rule.ruleId, rule.defaultSeverity);
        sevCombo->setCurrentIndex(effSev == FindingSeverity::Critical ? 1 : 0);
        if (rule.ruleId == "SOURCE_CONFIDENTIAL_MARKER") {
            connect(sevCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
                if (confidentialSeverityCombo_->currentIndex() != index) {
                    confidentialSeverityCombo_->setCurrentIndex(index);
                }
            });
            connect(confidentialSeverityCombo_, &QComboBox::currentIndexChanged, sevCombo, [sevCombo](int index) {
                if (sevCombo->currentIndex() != index) {
                    sevCombo->setCurrentIndex(index);
                }
            });
        }
        comboLay->addWidget(sevCombo);
        rulesTable_->setCellWidget(i, 2, comboWrap);

        const std::string descKey = "rule.desc." + rule.ruleId;
        const QString translatedDesc = I18n::tr(descKey.c_str());
        rulesTable_->setItem(i, 3, new QTableWidgetItem(
            translatedDesc == QString::fromStdString(descKey)
                ? QString::fromStdString(rule.description)
                : translatedDesc));
    }

    refreshTrustedAppsTable();

    diagStatusLabel_->setText(
        QString("<b>Status:</b> %1<br><b>Keyboard Hook:</b> %2<br><b>Database:</b> %3")
            .arg(coordinator_.statusDetail().toHtmlEscaped(),
                 coordinator_.isHookAvailable() ? "Active (WH_KEYBOARD_LL)" : "Unavailable / Degraded",
                 QString::fromStdWString(storage::Database::defaultDatabasePath().wstring()).toHtmlEscaped()));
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

    QString out;
    out += QString("Risk Level : %1\n").arg(
        snap.riskLevel == RiskLevel::Critical ? "Critical" :
        snap.riskLevel == RiskLevel::Warning  ? "Warning" :
        snap.riskLevel == RiskLevel::Safe     ? "Safe" : "Unknown/Unsupported");
    out += QString("Risk Score : %1 / 100\n").arg(snap.riskScore);
    out += QString("Summary    : %1\n").arg(QString::fromStdString(snap.summary));
    out += QString("HMAC-SHA256: %1\n").arg(QString::fromStdString(snap.contentHash));
    out += QString("Findings   : %1\n").arg(snap.findings.size());
    for (const auto& f : snap.findings) {
        out += QString("  - [%1] %2: %3 (preview: %4)\n")
                   .arg(f.severity == FindingSeverity::Critical ? "CRITICAL" : "WARNING",
                        QString::fromStdString(f.ruleId),
                        QString::fromStdString(f.displayMessage),
                        QString::fromStdString(f.redactedPreview));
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

void SettingsWindow::onSaveClicked() {
    policy::AppSettings s = coordinator_.settings();

    s.language = languageCombo_->currentData().toString().toStdString();
    s.startWithWindows = startWithWindowsCheck_->isChecked();
    s.startMonitoring = startMonitoringCheck_->isChecked();
    s.showTrayNotifications = trayNotificationsCheck_->isChecked();
    s.unknownDestinationIsExternal = unknownIsExternalCheck_->isChecked();

    s.warningAction = (warningActionCombo_->currentIndex() == 0) ? policy::PolicyAction::Confirm : policy::PolicyAction::Allow;
    s.criticalAction = (criticalActionCombo_->currentIndex() == 0) ? policy::PolicyAction::Confirm : policy::PolicyAction::Allow;
    s.approvalTtlMs = approvalTtlSpin_->value();
    s.maxTextBytes = static_cast<std::size_t>(maxTextKbSpin_->value()) * 1024;
    s.safeMaxScore = safeMaxScoreSpin_->value();
    s.warningMaxScore = warningMaxScoreSpin_->value();

    s.ruleConfig.internalDnsSuffixes = linesToVector(dnsSuffixesEdit_->toPlainText());
    s.ruleConfig.internalDomains = linesToVector(internalDomainsEdit_->toPlainText());
    s.ruleConfig.confidentialMarkers = linesToVector(confidentialMarkersEdit_->toPlainText());
    s.ruleConfig.codeRepositoryPaths = linesToVector(repoPathsEdit_->toPlainText());

    for (int i = 0; i < rulesTable_->rowCount(); ++i) {
        auto* idItem = rulesTable_->item(i, 1);
        auto* checkWrap = rulesTable_->cellWidget(i, 0);
        auto* comboWrap = rulesTable_->cellWidget(i, 2);
        auto* enCheck = checkWrap ? checkWrap->findChild<QCheckBox*>() : nullptr;
        auto* sevCombo = comboWrap ? comboWrap->findChild<QComboBox*>() : nullptr;
        if (idItem && enCheck && sevCombo) {
            const std::string id = idItem->text().toStdString();
            s.ruleConfig.ruleEnabled[id] = enCheck->isChecked();
            s.ruleConfig.severityOverrides[id] =
                (sevCombo->currentIndex() == 1) ? FindingSeverity::Critical : FindingSeverity::Warning;
        }
    }
    s.ruleConfig.severityOverrides["SOURCE_CONFIDENTIAL_MARKER"] =
        (confidentialSeverityCombo_->currentIndex() == 1) ? FindingSeverity::Critical : FindingSeverity::Warning;

    s.historyEnabled = historyEnabledCheck_->isChecked();
    s.retentionDays = retentionCombo_->currentData().toInt();
    s.storeRawClipboard = false;

    if (coordinator_.updateSettings(s)) {
        applyWindowsAutoStart(s.startWithWindows);
        I18n::setLanguageCode(s.language);
        retranslateUi();
        emit languageChanged();
        accept();
    } else {
        QMessageBox::critical(this, I18n::tr("status.error"), I18n::tr("settings.save_failed"));
    }
}

} // namespace csg::ui
