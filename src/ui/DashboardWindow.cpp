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
    card->setFrameShape(QFrame::StyledPanel);
    card->setStyleSheet("QFrame { background: #f8f9fa; border: 1px solid #dee2e6; border-radius: 6px; padding: 8px; }");
    auto* lay = new QVBoxLayout(card);
    titleOut = new QLabel("", card);
    titleOut->setStyleSheet("color: #6c757d; font-size: 11px; border: none;");
    valueOut = new QLabel("-", card);
    valueOut->setStyleSheet("font-size: 16px; font-weight: bold; color: #212529; border: none;");
    lay->addWidget(titleOut);
    lay->addWidget(valueOut);
    return card;
}

} // namespace

DashboardWindow::DashboardWindow(enforcement::PasteCoordinator& coordinator, QWidget* parent)
    : QMainWindow(parent), coordinator_(coordinator) {
    setWindowIcon(I18n::createAppIcon());
    resize(880, 560);

    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);
    root->setSpacing(12);

    auto* headerRow = new QHBoxLayout();
    statusBadge_ = new QLabel("", central);
    statusBadge_->setStyleSheet("background: #6c757d; color: white; font-weight: bold; padding: 6px 12px; border-radius: 4px;");
    statusDetailLabel_ = new QLabel("", central);
    statusDetailLabel_->setWordWrap(true);

    toggleBtn_ = new QPushButton("", central);
    headerRow->addWidget(statusBadge_);
    headerRow->addWidget(statusDetailLabel_, 1);
    headerRow->addWidget(toggleBtn_);
    root->addLayout(headerRow);

    auto* cardsRow = new QHBoxLayout();
    cardsRow->addWidget(makeMetricCard(currentRiskTitle_, currentRiskValue_, central));
    cardsRow->addWidget(makeMetricCard(lastAnalyzedTitle_, lastAnalyzedValue_, central));
    cardsRow->addWidget(makeMetricCard(warningTodayTitle_, warningTodayValue_, central));
    cardsRow->addWidget(makeMetricCard(criticalTodayTitle_, criticalTodayValue_, central));
    root->addLayout(cardsRow);

    auto* actionsRow = new QHBoxLayout();
    trustedBtn_ = new QPushButton("", central);
    settingsBtn_ = new QPushButton("", central);
    testBtn_ = new QPushButton("", central);
    actionsRow->addWidget(trustedBtn_);
    actionsRow->addWidget(settingsBtn_);
    actionsRow->addWidget(testBtn_);
    actionsRow->addStretch();
    root->addLayout(actionsRow);

    histLabel_ = new QLabel("", central);
    root->addWidget(histLabel_);

    historyWidget_ = new HistoryWidget(coordinator_.eventRepository(), central);
    root->addWidget(historyWidget_, 1);

    setCentralWidget(central);

    connect(toggleBtn_, &QPushButton::clicked, this, &DashboardWindow::toggleMonitoringRequested);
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
    currentRiskTitle_->setText(I18n::tr("dash.card_risk"));
    lastAnalyzedTitle_->setText(I18n::tr("dash.card_last_analysis"));
    warningTodayTitle_->setText(I18n::tr("dash.card_warnings"));
    criticalTodayTitle_->setText(I18n::tr("dash.card_critical"));
    trustedBtn_->setText(I18n::tr("dash.btn_trusted"));
    settingsBtn_->setText(I18n::tr("dash.btn_settings"));
    testBtn_->setText(I18n::tr("dash.btn_diag"));
    histLabel_->setText(I18n::tr("dash.recent_events"));

    historyWidget_->retranslateUi();
    updateStatus(lastStatus_, lastDetail_);
    updateSnapshot(lastSnapshot_);
}

void DashboardWindow::updateStatus(enforcement::GuardStatus status, const QString& detail) {
    lastStatus_ = status;
    lastDetail_ = detail;
    statusDetailLabel_->setText(detail);
    switch (status) {
        case enforcement::GuardStatus::Monitoring:
            statusBadge_->setText(I18n::tr("status.monitoring"));
            statusBadge_->setStyleSheet("background: #1f8b4c; color: white; font-weight: bold; padding: 6px 12px; border-radius: 4px;");
            toggleBtn_->setText(I18n::tr("dash.pause_btn"));
            break;
        case enforcement::GuardStatus::Degraded:
            statusBadge_->setText(I18n::tr("status.degraded"));
            statusBadge_->setStyleSheet("background: #d97706; color: white; font-weight: bold; padding: 6px 12px; border-radius: 4px;");
            toggleBtn_->setText(I18n::tr("dash.pause_btn"));
            break;
        case enforcement::GuardStatus::Paused:
            statusBadge_->setText(I18n::tr("status.paused"));
            statusBadge_->setStyleSheet("background: #6c757d; color: white; font-weight: bold; padding: 6px 12px; border-radius: 4px;");
            toggleBtn_->setText(I18n::tr("dash.resume_btn"));
            break;
        case enforcement::GuardStatus::Error:
            statusBadge_->setText(I18n::tr("status.error"));
            statusBadge_->setStyleSheet("background: #c62828; color: white; font-weight: bold; padding: 6px 12px; border-radius: 4px;");
            toggleBtn_->setText(I18n::tr("dash.retry_btn"));
            break;
    }
}

void DashboardWindow::updateSnapshot(const ClipboardSnapshot& snapshot) {
    lastSnapshot_ = snapshot;
    QString riskText;
    switch (snapshot.riskLevel) {
        case RiskLevel::Safe:        riskText = I18n::tr("risk.safe").arg(snapshot.riskScore); break;
        case RiskLevel::Warning:     riskText = I18n::tr("risk.warning").arg(snapshot.riskScore); break;
        case RiskLevel::Critical:    riskText = I18n::tr("risk.critical").arg(snapshot.riskScore); break;
        case RiskLevel::Unsupported: riskText = I18n::tr("risk.unsupported"); break;
        case RiskLevel::Unknown:     riskText = I18n::tr("risk.unknown"); break;
    }
    currentRiskValue_->setText(riskText);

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
