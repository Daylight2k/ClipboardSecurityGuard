#include "ui/ConfirmationDialog.h"

#include "platform/windows/ForegroundProcessResolver.h"
#include "policy/TrustedAppStore.h"
#include "ui/I18n.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMessageBox>
#include <QVBoxLayout>

namespace csg::ui {

namespace {

QString findAlertGifPath(bool isCritical) {
    const QString fileName = isCritical ? QStringLiteral("critical.gif") : QStringLiteral("warning.gif");
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath("alerts/" + fileName),
        QDir(appDir).filePath("resources/alerts/" + fileName),
        QDir::current().filePath("resources/alerts/" + fileName)
    };
    for (const QString& path : candidates) {
        if (QFileInfo::exists(path)) {
            return path;
        }
    }
    return {};
}

} // namespace

ConfirmationDialog::ConfirmationDialog(
    const enforcement::PendingPastePrompt& prompt,
    QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::WindowStaysOnTopHint | Qt::WindowTitleHint | Qt::WindowCloseButtonHint),
      requestId_(prompt.requestId),
      destination_(prompt.destination),
      remainingSeconds_(std::max(1, prompt.approvalTtlMs / 1000)) {
    const bool isCritical = prompt.prominent || prompt.snapshot.riskLevel == RiskLevel::Critical;
    const bool isCopy = prompt.isCopyGuard;
    setWindowTitle(isCopy ? I18n::tr("confirm.copy_title") : I18n::tr("confirm.title"));
    setWindowIcon(I18n::createAppIcon());
    setMinimumWidth(560);
    setModal(true);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 18);
    root->setSpacing(14);

    // Header Card: [Animated Warning/Critical GIF] + [Title, Subtitle, Source -> Destination]
    auto* headerCard = new QFrame(this);
    headerCard->setStyleSheet(
        isCritical
            ? "QFrame { background-color: #8b1e1e; border-radius: 10px; }"
            : "QFrame { background-color: #9a5b00; border-radius: 10px; }");
    auto* headerLay = new QHBoxLayout(headerCard);
    headerLay->setContentsMargins(14, 14, 16, 14);
    headerLay->setSpacing(14);

    const QString gifPath = findAlertGifPath(isCritical);
    if (!gifPath.isEmpty()) {
        alertMovie_ = new QMovie(gifPath, QByteArray(), this);
        if (alertMovie_->isValid()) {
            alertMovie_->setScaledSize(QSize(68, 68));
            auto* gifLabel = new QLabel(headerCard);
            gifLabel->setFixedSize(72, 72);
            gifLabel->setAlignment(Qt::AlignCenter);
            gifLabel->setStyleSheet("background-color: rgba(255, 255, 255, 0.92); border-radius: 8px;");
            gifLabel->setMovie(alertMovie_);
            alertMovie_->start();
            headerLay->addWidget(gifLabel, 0, Qt::AlignVCenter);
        }
    }

    auto* headerTextCol = new QVBoxLayout();
    headerTextCol->setSpacing(5);

    const QString bannerText = isCopy
        ? (isCritical ? I18n::tr("confirm.copy_banner_critical") : I18n::tr("confirm.copy_banner_warning"))
        : (isCritical ? I18n::tr("confirm.banner_critical") : I18n::tr("confirm.banner_warning"));

    auto* titleLabel = new QLabel(bannerText, headerCard);
    titleLabel->setWordWrap(true);
    titleLabel->setAccessibleName(titleLabel->text());
    titleLabel->setStyleSheet("color: #ffffff; font-size: 15px; font-weight: 700; background: transparent;");
    headerTextCol->addWidget(titleLabel);

    auto* subtitleLabel = new QLabel(
        isCopy
            ? (isCritical ? I18n::tr("confirm.copy_sub_critical") : I18n::tr("confirm.copy_sub_warning"))
            : (isCritical ? I18n::tr("confirm.sub_critical") : I18n::tr("confirm.sub_warning")),
        headerCard);
    subtitleLabel->setWordWrap(true);
    subtitleLabel->setStyleSheet("color: rgba(255, 255, 255, 0.92); font-size: 12.5px; background: transparent;");
    headerTextCol->addWidget(subtitleLabel);

    // Compact Source -> Destination info (no executable path, no mode/shortcut)
    QString sourceName = I18n::tr("dest.unknown");
    if (prompt.snapshot.sourceExecutablePath.has_value() && !prompt.snapshot.sourceExecutablePath->empty()) {
        sourceName = QString::fromStdWString(
            platform::win::ForegroundProcessResolver::extractExecutableName(*prompt.snapshot.sourceExecutablePath));
    } else if (isCopy && destination_.resolved && !destination_.executableName.empty()) {
        sourceName = QString::fromStdWString(destination_.executableName);
    }

    const QString destName = destination_.resolved
        ? QString::fromStdWString(destination_.executableName)
        : (destination_.accessDenied ? I18n::tr("dest.unknown_elevated") : I18n::tr("dest.unknown"));

    auto* appsLabel = new QLabel(
        isCopy
            ? I18n::tr("confirm.copy_src_html").arg(sourceName.toHtmlEscaped())
            : I18n::tr("confirm.dest_html").arg(sourceName.toHtmlEscaped(), destName.toHtmlEscaped()),
        headerCard);
    appsLabel->setWordWrap(true);
    appsLabel->setTextFormat(Qt::RichText);
    appsLabel->setStyleSheet(
        "color: #ffffff; font-size: 12.5px; background-color: rgba(0, 0, 0, 0.18); "
        "border-radius: 6px; padding: 4px 10px; margin-top: 2px;");
    headerTextCol->addWidget(appsLabel);

    headerLay->addLayout(headerTextCol, 1);
    root->addWidget(headerCard);

    // Findings section
    auto* findingsTitle = new QLabel(I18n::tr("confirm.findings_title"), this);
    findingsTitle->setStyleSheet("color: #111827; font-size: 13px;");
    root->addWidget(findingsTitle);

    auto* findingsList = new QListWidget(this);
    findingsList->setObjectName("FindingsList");
    findingsList->setMaximumHeight(130);
    findingsList->setSelectionMode(QAbstractItemView::NoSelection);
    findingsList->setAccessibleName("Detected sensitive patterns list");
    for (const auto& f : prompt.snapshot.findings) {
        const QString sev = (f.severity == FindingSeverity::Critical)
            ? QString("[%1]").arg(I18n::tr("severity.critical").toUpper())
            : QString("[%1]").arg(I18n::tr("severity.warning").toUpper());
        const QString locMsg = I18n::trKey("rule.desc." + f.ruleId, f.displayMessage);
        QString line = QString("%1 %2").arg(sev, locMsg);
        if (!f.redactedPreview.empty()) {
            line += QString(" — %1").arg(QString::fromStdString(f.redactedPreview));
        }
        findingsList->addItem(line);
    }
    if (findingsList->count() == 0) {
        findingsList->addItem(QString::fromStdString(prompt.snapshot.summary));
    }
    root->addWidget(findingsList);

    countdownLabel_ = new QLabel(I18n::tr("confirm.countdown").arg(remainingSeconds_), this);
    countdownLabel_->setStyleSheet("color: #6b7280; font-size: 12px;");
    root->addWidget(countdownLabel_);

    // Bottom button row
    auto* btnRow = new QHBoxLayout();
    btnRow->setSpacing(10);

    allowOnceBtn_ = new QPushButton(isCopy ? I18n::tr("confirm.copy_btn_allow") : I18n::tr("confirm.btn_allow"), this);
    allowOnceBtn_->setAccessibleName(allowOnceBtn_->text());

    cancelBtn_ = new QPushButton(isCopy ? I18n::tr("confirm.copy_btn_block") : I18n::tr("confirm.btn_cancel"), this);
    cancelBtn_->setObjectName("PrimaryButton");
    cancelBtn_->setAccessibleName(cancelBtn_->text());
    cancelBtn_->setDefault(true);

    trustBtn_ = new QPushButton(I18n::tr("confirm.btn_trust"), this);
    trustBtn_->setAccessibleName(trustBtn_->text());
    trustBtn_->setVisible(!isCopy);
    trustBtn_->setEnabled(!isCopy && destination_.resolved && !destination_.normalizedPath.empty());

    btnRow->addWidget(allowOnceBtn_);
    btnRow->addWidget(cancelBtn_);
    btnRow->addStretch();
    btnRow->addWidget(trustBtn_);
    root->addLayout(btnRow);

    connect(allowOnceBtn_, &QPushButton::clicked, this, &ConfirmationDialog::onAllowOnceClicked);
    connect(cancelBtn_, &QPushButton::clicked, this, &ConfirmationDialog::onCancelClicked);
    connect(trustBtn_, &QPushButton::clicked, this, &ConfirmationDialog::onTrustAppClicked);

    countdownTimer_.setInterval(1000);
    connect(&countdownTimer_, &QTimer::timeout, this, &ConfirmationDialog::onCountdownTick);
    countdownTimer_.start();

    cancelBtn_->setFocus();
}

void ConfirmationDialog::invalidateAndClose(const QString& reason) {
    countdownTimer_.stop();
    choice_ = enforcement::ConfirmationChoice::Cancel;
    countdownLabel_->setText(reason);
    reject();
}

void ConfirmationDialog::onCountdownTick() {
    --remainingSeconds_;
    if (remainingSeconds_ <= 0) {
        invalidateAndClose(I18n::tr("confirm.expired"));
        return;
    }
    countdownLabel_->setText(I18n::tr("confirm.countdown").arg(remainingSeconds_));
}

void ConfirmationDialog::onAllowOnceClicked() {
    countdownTimer_.stop();
    choice_ = enforcement::ConfirmationChoice::AllowOnce;
    accept();
}

void ConfirmationDialog::onCancelClicked() {
    countdownTimer_.stop();
    choice_ = enforcement::ConfirmationChoice::Cancel;
    reject();
}

void ConfirmationDialog::onTrustAppClicked() {
    if (!destination_.resolved) {
        return;
    }

    QString warningText = I18n::tr("confirm.trust_body")
        .arg(QString::fromStdWString(destination_.executableName),
             QString::fromStdWString(destination_.executablePath));

    if (policy::TrustedAppStore::isWritableTempPath(destination_.normalizedPath)) {
        warningText += I18n::tr("confirm.trust_temp_warn");
    }

    const auto reply = QMessageBox::warning(
        this,
        I18n::tr("confirm.trust_title"),
        warningText,
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);

    if (reply == QMessageBox::Yes) {
        countdownTimer_.stop();
        choice_ = enforcement::ConfirmationChoice::TrustAndAllowOnce;
        accept();
    }
}

} // namespace csg::ui
