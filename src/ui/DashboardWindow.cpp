#include "ui/DashboardWindow.h"

#include "ui/I18n.h"

#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QTransform>
#include <QVBoxLayout>

#include <cmath>

namespace csg::ui {

namespace {

QIcon createSettingsGearIcon() {
    // Render at 48x48 (2x HiDPI) for a crisp Windows 11 Settings cog silhouette.
    constexpr int kSize = 48;
    QPixmap pix(kSize, kSize);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QPointF center(kSize / 2.0, kSize / 2.0);

    // Build solid 8-tooth Windows Settings gear path
    QPainterPath outer;
    outer.addEllipse(center, 14.2, 14.2);

    for (int i = 0; i < 8; ++i) {
        const double deg = i * 45.0;
        QTransform tf;
        tf.translate(center.x(), center.y());
        tf.rotate(deg);

        QPainterPath tooth;
        tooth.addRoundedRect(QRectF(-3.4, -19.2, 6.8, 7.6), 1.8, 1.8);
        outer = outer.united(tf.map(tooth));
    }

    // Subtract crisp inner circle (Windows 11 Settings gear ring)
    QPainterPath hole;
    hole.addEllipse(center, 7.6, 7.6);
    QPainterPath gear = outer.subtracted(hole);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#374151"));
    p.drawPath(gear);

    return QIcon(pix);
}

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
    resize(980, 700);

    auto* shell = new QWidget(this);
    auto* shellLay = new QVBoxLayout(shell);
    shellLay->setContentsMargins(0, 0, 0, 0);
    shellLay->setSpacing(0);

    mainStack_ = new QStackedWidget(shell);

    auto* dashboardPage = new QWidget(mainStack_);
    auto* root = new QVBoxLayout(dashboardPage);
    root->setContentsMargins(20, 18, 20, 14);
    root->setSpacing(14);

    // Top status card: [Settings gear icon] [3-state sliding pill switch] [Status description]
    auto* statusCard = new QFrame(dashboardPage);
    statusCard->setObjectName("CardFrame");
    auto* headerRow = new QHBoxLayout(statusCard);
    headerRow->setContentsMargins(14, 12, 16, 12);
    headerRow->setSpacing(12);

    settingsIconBtn_ = new QPushButton(statusCard);
    settingsIconBtn_->setIcon(createSettingsGearIcon());
    settingsIconBtn_->setIconSize(QSize(20, 20));
    settingsIconBtn_->setFixedSize(38, 38);
    settingsIconBtn_->setCursor(Qt::PointingHandCursor);
    settingsIconBtn_->setStyleSheet(
        "QPushButton { background-color: #f3f4f6; border: 1px solid #dce1e8; border-radius: 19px; padding: 0px; }"
        "QPushButton:hover { background-color: #e5e9f0; border-color: #bfc7d4; }"
        "QPushButton:pressed { background-color: #dce2ec; }");

    modeSwitch_ = new ModeSegmentedSwitch(statusCard);
    statusDetailLabel_ = new QLabel("", statusCard);
    statusDetailLabel_->setWordWrap(true);
    statusDetailLabel_->setStyleSheet("color: #1f2937; font-size: 13px; border: none; background: transparent;");

    headerRow->addWidget(settingsIconBtn_);
    headerRow->addWidget(modeSwitch_);
    headerRow->addWidget(statusDetailLabel_, 1);
    root->addWidget(statusCard);

    // 4 equal-width metric cards
    auto* cardsRow = new QHBoxLayout();
    cardsRow->setSpacing(12);
    cardsRow->addWidget(makeMetricCard(currentRiskTitle_, currentRiskValue_, dashboardPage), 1);
    cardsRow->addWidget(makeMetricCard(lastAnalyzedTitle_, lastAnalyzedValue_, dashboardPage), 1);
    cardsRow->addWidget(makeMetricCard(warningTodayTitle_, warningTodayValue_, dashboardPage), 1);
    cardsRow->addWidget(makeMetricCard(criticalTodayTitle_, criticalTodayValue_, dashboardPage), 1);
    root->addLayout(cardsRow);

    // Redacted event history (includes header row + filter + table)
    historyWidget_ = new HistoryWidget(coordinator_.eventRepository(), dashboardPage);
    root->addWidget(historyWidget_, 1);

    // Embedded Settings page inside the same window (zero pop-up windows!)
    settingsPage_ = new SettingsWindow(coordinator_, mainStack_);

    mainStack_->addWidget(dashboardPage);
    mainStack_->addWidget(settingsPage_);
    mainStack_->setCurrentIndex(0);

    shellLay->addWidget(mainStack_, 1);

    // Bottom animated GIF marquee banner (auto-hidden if no GIFs found)
    auto* bannerWrap = new QWidget(shell);
    bannerWrap->setStyleSheet("background: transparent;");
    auto* bannerLay = new QVBoxLayout(bannerWrap);
    bannerLay->setContentsMargins(20, 0, 20, 14);
    gifBanner_ = new GifBannerWidget(bannerWrap);
    bannerLay->addWidget(gifBanner_);
    bannerWrap->setVisible(gifBanner_->hasBanners());
    shellLay->addWidget(bannerWrap);

    setCentralWidget(shell);

    connect(settingsIconBtn_, &QPushButton::clicked, this, [this]() { showSettingsPage(0); });
    connect(settingsPage_, &SettingsWindow::closeRequested, this, &DashboardWindow::showDashboardPage);
    connect(settingsPage_, &SettingsWindow::languageChanged, this, [this]() {
        retranslateUi();
        emit languageChanged();
    });
    connect(modeSwitch_, &ModeSegmentedSwitch::indexClicked, this, &DashboardWindow::guardSwitchSelected);
    connect(historyWidget_, &HistoryWidget::historyCleared, this, &DashboardWindow::refreshMetricsAndHistory);

    lastStatus_ = coordinator_.status();
    lastDetail_ = coordinator_.statusDetail();
    lastSnapshot_ = coordinator_.latestSnapshot();

    retranslateUi();
    refreshMetricsAndHistory();
}

void DashboardWindow::showDashboardPage() {
    refreshMetricsAndHistory();
    mainStack_->setCurrentIndex(0);
}

void DashboardWindow::showSettingsPage(int tabIndex) {
    settingsPage_->selectTab(tabIndex);
    mainStack_->setCurrentIndex(1);
}

void DashboardWindow::retranslateUi() {
    setWindowTitle(I18n::tr("dash.title"));
    settingsIconBtn_->setToolTip(I18n::tr("tray.settings"));
    settingsIconBtn_->setAccessibleName(I18n::tr("tray.settings"));
    modeSwitch_->setLabels(I18n::tr("switch.off"), I18n::tr("switch.paste"), I18n::tr("switch.copy"));
    currentRiskTitle_->setText(I18n::tr("dash.card_risk"));
    lastAnalyzedTitle_->setText(I18n::tr("dash.card_last_analysis"));
    warningTodayTitle_->setText(I18n::tr("dash.card_warnings"));
    criticalTodayTitle_->setText(I18n::tr("dash.card_critical"));

    historyWidget_->retranslateUi();
    if (settingsPage_) {
        settingsPage_->retranslateUi();
    }
    updateStatus(lastStatus_, lastDetail_);
    updateSnapshot(lastSnapshot_);
}

void DashboardWindow::updateProtectionMode(policy::ProtectionMode) {
    updateStatus(lastStatus_, lastDetail_);
}

void DashboardWindow::updateStatus(enforcement::GuardStatus status, const QString& detail) {
    lastStatus_ = status;
    lastDetail_ = detail;

    const bool isCopyMode = (coordinator_.protectionMode() == policy::ProtectionMode::CopyGuard);
    switch (status) {
        case enforcement::GuardStatus::Monitoring:
            modeSwitch_->setCurrentIndex(isCopyMode ? 2 : 1, true);
            statusDetailLabel_->setText(
                isCopyMode ? I18n::tr("status.detail_monitoring_copy")
                           : I18n::tr("status.detail_monitoring_paste"));
            break;
        case enforcement::GuardStatus::Degraded:
            modeSwitch_->setCurrentIndex(isCopyMode ? 2 : 1, true);
            statusDetailLabel_->setText(I18n::tr("status.detail_degraded"));
            break;
        case enforcement::GuardStatus::Paused:
            modeSwitch_->setCurrentIndex(0, true);
            statusDetailLabel_->setText(I18n::tr("status.detail_paused"));
            break;
        case enforcement::GuardStatus::Error:
            modeSwitch_->setCurrentIndex(0, true);
            statusDetailLabel_->setText(I18n::tr("status.detail_error"));
            break;
    }
}

void DashboardWindow::updateSnapshot(const ClipboardSnapshot& snapshot) {
    lastSnapshot_ = snapshot;
    QString riskText;
    QString color = "#111827";
    switch (snapshot.riskLevel) {
        case RiskLevel::Safe:
            riskText = I18n::tr("risk.safe");
            color = "#1f9d55";
            break;
        case RiskLevel::Warning:
            riskText = I18n::tr("risk.warning");
            color = "#d97706";
            break;
        case RiskLevel::Critical:
            riskText = I18n::tr("risk.critical");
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
