#include "ui/DashboardWindow.h"

#include "ui/I18n.h"

#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QVBoxLayout>

namespace csg::ui {

namespace {

QFrame* makeMetricCard(QLabel*& titleOut, QLabel*& valueOut, QWidget* parent) {
    auto* card = new QFrame(parent);
    card->setObjectName("CardFrame");
    auto* lay = new QVBoxLayout(card);
    lay->setContentsMargins(16, 14, 16, 14);
    lay->setSpacing(6);

    titleOut = new QLabel("", card);
    titleOut->setStyleSheet("color: #6b7280; font-size: 12px; font-weight: 500; border: none; background: transparent;");
    valueOut = new QLabel("-", card);
    valueOut->setStyleSheet("font-size: 22px; font-weight: 700; color: #111827; border: none; background: transparent;");

    lay->addWidget(titleOut);
    lay->addWidget(valueOut);
    return card;
}

} // namespace

DashboardWindow::DashboardWindow(enforcement::PasteCoordinator& coordinator, QWidget* parent)
    : QMainWindow(parent), coordinator_(coordinator) {
    setWindowIcon(I18n::createAppIcon());
    resize(960, 620);

    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(20, 18, 20, 18);
    root->setSpacing(14);

    // Top status card
    auto* statusCard = new QFrame(central);
    statusCard->setObjectName("CardFrame");
    auto* headerRow = new QHBoxLayout(statusCard);
    headerRow->setContentsMargins(16, 12, 16, 12);
    headerRow->setSpacing(12);

    statusBadge_ = new QLabel("", statusCard);
    statusDetailLabel_ = new QLabel("", statusCard);
    statusDetailLabel_->setWordWrap(true);
    statusDetailLabel_->setStyleSheet("color: #1f2937; font-size: 13px; border: none; background: transparent;");

    modeLabel_ = new QLabel("", statusCard);
    modeLabel_->setStyleSheet("color: #4b5563; font-size: 12px; font-weight: 600; border: none; background: transparent;");
    modeCombo_ = new QComboBox(statusCard);
    modeCombo_->addItem("", static_cast<int>(policy::ProtectionMode::PasteGuard));
    modeCombo_->addItem("", static_cast<int>(policy::ProtectionMode::CopyGuard));
    modeCombo_->setMinimumWidth(155);
    modeCombo_->setFixedHeight(32);

    toggleBtn_ = new QPushButton("", statusCard);
    headerRow->addWidget(statusBadge_);
    headerRow->addWidget(statusDetailLabel_, 1);
    headerRow->addWidget(modeLabel_);
    headerRow->addWidget(modeCombo_);
    headerRow->addWidget(toggleBtn_);
    root->addWidget(statusCard);

    // 4 equal-width metric cards
    auto* cardsRow = new QHBoxLayout();
    cardsRow->setSpacing(12);
    cardsRow->addWidget(makeMetricCard(currentRiskTitle_, currentRiskValue_, central), 1);
    cardsRow->addWidget(makeMetricCard(lastAnalyzedTitle_, lastAnalyzedValue_, central), 1);
    cardsRow->addWidget(makeMetricCard(warningTodayTitle_, warningTodayValue_, central), 1);
    cardsRow->addWidget(makeMetricCard(criticalTodayTitle_, criticalTodayValue_, central), 1);
    root->addLayout(cardsRow);

    // Action buttons row
    auto* actionsRow = new QHBoxLayout();
    actionsRow->setSpacing(10);
    trustedBtn_ = new QPushButton("", central);
    settingsBtn_ = new QPushButton("", central);
    testBtn_ = new QPushButton("", central);
    actionsRow->addWidget(trustedBtn_);
    actionsRow->addWidget(settingsBtn_);
    actionsRow->addWidget(testBtn_);
    actionsRow->addStretch();
    root->addLayout(actionsRow);

    // Redacted event history (includes header row + filter + table)
    histLabel_ = nullptr;
    historyWidget_ = new HistoryWidget(coordinator_.eventRepository(), central);
    root->addWidget(historyWidget_, 1);

    setCentralWidget(central);

    connect(toggleBtn_, &QPushButton::clicked, this, &DashboardWindow::toggleMonitoringRequested);
    connect(modeCombo_, &QComboBox::activated, this, [this](int idx) {
        const auto mode = static_cast<policy::ProtectionMode>(modeCombo_->itemData(idx).toInt());
        emit protectionModeSelected(mode);
    });
    connect(trustedBtn_, &QPushButton::clicked, this, &DashboardWindow::openTrustedAppsRequested);
    connect(settingsBtn_, &QPushButton::clicked, this, &DashboardWindow::openSettingsRequested);
    connect(testBtn_, &QPushButton::clicked, this, &DashboardWindow::openDiagnosticsRequested);
    connect(historyWidget_, &HistoryWidget::historyCleared, this, &DashboardWindow::refreshMetricsAndHistory);

    lastStatus_ = coordinator_.status();
    lastDetail_ = coordinator_.statusDetail();
    lastSnapshot_ = coordinator_.latestSnapshot();

    retranslateUi();
    refreshMetricsAndHistory();
}

void DashboardWindow::retranslateUi() {
    setWindowTitle(I18n::tr("dash.title"));
    modeLabel_->setText(I18n::tr("mode.label"));
    modeCombo_->setItemText(0, I18n::tr("mode.paste"));
    modeCombo_->setItemText(1, I18n::tr("mode.copy"));
    updateProtectionMode(coordinator_.protectionMode());
    currentRiskTitle_->setText(I18n::tr("dash.card_risk"));
    lastAnalyzedTitle_->setText(I18n::tr("dash.card_last_analysis"));
    warningTodayTitle_->setText(I18n::tr("dash.card_warnings"));
    criticalTodayTitle_->setText(I18n::tr("dash.card_critical"));
    trustedBtn_->setText(I18n::tr("dash.btn_trusted"));
    settingsBtn_->setText(I18n::tr("dash.btn_settings"));
    testBtn_->setText(I18n::tr("dash.btn_diag"));

    historyWidget_->retranslateUi();
    updateStatus(lastStatus_, lastDetail_);
    updateSnapshot(lastSnapshot_);
}

void DashboardWindow::updateProtectionMode(policy::ProtectionMode mode) {
    const int idx = (mode == policy::ProtectionMode::CopyGuard) ? 1 : 0;
    if (modeCombo_->currentIndex() != idx) {
        modeCombo_->blockSignals(true);
        modeCombo_->setCurrentIndex(idx);
        modeCombo_->blockSignals(false);
    }
    updateStatus(lastStatus_, lastDetail_);
}

void DashboardWindow::updateStatus(enforcement::GuardStatus status, const QString& detail) {
    lastStatus_ = status;
    lastDetail_ = detail;

    const bool isCopyMode = (coordinator_.protectionMode() == policy::ProtectionMode::CopyGuard);
    const QString pillBase = "color: #ffffff; font-size: 11px; font-weight: 700; "
                             "padding: 5px 14px; border-radius: 13px; border: none;";
    switch (status) {
        case enforcement::GuardStatus::Monitoring:
            statusBadge_->setText(I18n::tr("status.monitoring"));
            statusBadge_->setStyleSheet("background-color: #22a559; " + pillBase);
            statusDetailLabel_->setText(
                isCopyMode ? I18n::tr("status.detail_monitoring_copy")
                           : I18n::tr("status.detail_monitoring_paste"));
            toggleBtn_->setText(QString::fromUtf8("\xE2\x8F\xB8 ") + I18n::tr("dash.pause_btn"));
            break;
        case enforcement::GuardStatus::Degraded:
            statusBadge_->setText(I18n::tr("status.degraded"));
            statusBadge_->setStyleSheet("background-color: #d97706; " + pillBase);
            statusDetailLabel_->setText(I18n::tr("status.detail_degraded"));
            toggleBtn_->setText(QString::fromUtf8("\xE2\x8F\xB8 ") + I18n::tr("dash.pause_btn"));
            break;
        case enforcement::GuardStatus::Paused:
            statusBadge_->setText(I18n::tr("status.paused"));
            statusBadge_->setStyleSheet("background-color: #6b7280; " + pillBase);
            statusDetailLabel_->setText(I18n::tr("status.detail_paused"));
            toggleBtn_->setText(QString::fromUtf8("\xE2\x96\xB6 ") + I18n::tr("dash.resume_btn"));
            break;
        case enforcement::GuardStatus::Error:
            statusBadge_->setText(I18n::tr("status.error"));
            statusBadge_->setStyleSheet("background-color: #c62828; " + pillBase);
            statusDetailLabel_->setText(I18n::tr("status.detail_error"));
            toggleBtn_->setText(I18n::tr("dash.retry_btn"));
            break;
    }
}

void DashboardWindow::updateSnapshot(const ClipboardSnapshot& snapshot) {
    lastSnapshot_ = snapshot;
    QString riskText;
    QString color = "#111827";
    switch (snapshot.riskLevel) {
        case RiskLevel::Safe:
            riskText = I18n::tr("risk.safe").arg(snapshot.riskScore);
            color = "#1f9d55";
            break;
        case RiskLevel::Warning:
            riskText = I18n::tr("risk.warning").arg(snapshot.riskScore);
            color = "#d97706";
            break;
        case RiskLevel::Critical:
            riskText = I18n::tr("risk.critical").arg(snapshot.riskScore);
            color = "#c62828";
            break;
        case RiskLevel::Unsupported:
            riskText = I18n::tr("risk.unsupported");
            color = "#6b7280";
            break;
        case RiskLevel::Unknown:
            riskText = I18n::tr("risk.unknown");
            color = "#6b7280";
            break;
    }
    currentRiskValue_->setText(riskText);
    currentRiskValue_->setStyleSheet(
        QString("font-size: 22px; font-weight: 700; color: %1; border: none; background: transparent;").arg(color));

    if (snapshot.sequenceNumber != 0) {
        lastAnalyzedValue_->setText(QDateTime::currentDateTime().toString("HH:mm:ss"));
    }
}

void DashboardWindow::refreshMetricsAndHistory() {
    const auto counts = coordinator_.eventRepository().todayCounts();
    warningTodayValue_->setText(QString::number(counts.warningCount));
    criticalTodayValue_->setText(QString::number(counts.criticalCount));
    historyWidget_->refresh();
}

void DashboardWindow::closeEvent(QCloseEvent* event) {
    hide();
    event->ignore();
}

} // namespace csg::ui
