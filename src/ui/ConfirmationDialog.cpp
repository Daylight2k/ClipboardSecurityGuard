#include "ui/ConfirmationDialog.h"

#include "policy/TrustedAppStore.h"
#include "ui/I18n.h"

#include <QHBoxLayout>
#include <QListWidget>
#include <QMessageBox>
#include <QVBoxLayout>

namespace csg::ui {

ConfirmationDialog::ConfirmationDialog(
    const enforcement::PendingPastePrompt& prompt,
    QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::WindowStaysOnTopHint | Qt::WindowTitleHint | Qt::WindowCloseButtonHint),
      requestId_(prompt.requestId),
      destination_(prompt.destination),
      remainingSeconds_(std::max(1, prompt.approvalTtlMs / 1000)) {
    const bool isCritical = prompt.prominent || prompt.snapshot.riskLevel == RiskLevel::Critical;
    setWindowTitle(I18n::tr("confirm.title"));
    setWindowIcon(I18n::createAppIcon());
    setMinimumWidth(540);
    setModal(true);

    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);

    auto* banner = new QLabel(
        (isCritical ? I18n::tr("confirm.banner_critical") : I18n::tr("confirm.banner_warning"))
            .arg(prompt.snapshot.riskScore),
        this);
    banner->setWordWrap(true);
    banner->setAccessibleName(banner->text());
    banner->setStyleSheet(
        isCritical
            ? "background-color: #8b1e1e; color: #ffffff; font-weight: bold; padding: 10px; border-radius: 4px;"
            : "background-color: #8a5a00; color: #ffffff; font-weight: bold; padding: 10px; border-radius: 4px;");
    root->addWidget(banner);

    auto* subtitle = new QLabel(
        isCritical ? I18n::tr("confirm.sub_critical") : I18n::tr("confirm.sub_warning"),
        this);
    subtitle->setWordWrap(true);
    root->addWidget(subtitle);

    const QString destName = destination_.resolved
        ? QString::fromStdWString(destination_.executableName)
        : (destination_.accessDenied ? "Unknown (Elevated / Access Denied)" : "Unknown Application");
    const QString destPath = destination_.resolved
        ? QString::fromStdWString(destination_.executablePath)
        : (destination_.accessDenied
               ? "Executable path inaccessible (UIPI may block synthetic paste replay into elevated apps)."
               : "Could not resolve executable identity.");

    auto* destLabel = new QLabel(
        I18n::tr("confirm.dest_html")
            .arg(destName.toHtmlEscaped(), destPath.toHtmlEscaped(), toString(prompt.shortcut)),
        this);
    destLabel->setWordWrap(true);
    destLabel->setTextFormat(Qt::RichText);
    root->addWidget(destLabel);

    auto* findingsTitle = new QLabel(I18n::tr("confirm.findings_title"), this);
    root->addWidget(findingsTitle);

    auto* findingsList = new QListWidget(this);
    findingsList->setMaximumHeight(130);
    findingsList->setAccessibleName("Detected sensitive patterns list");
    for (const auto& f : prompt.snapshot.findings) {
        const QString sev = (f.severity == FindingSeverity::Critical) ? "[CRITICAL]" : "[WARNING]";
        QString line = QString("%1 %2").arg(sev, QString::fromStdString(f.displayMessage));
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
    countdownLabel_->setStyleSheet("color: #555555;");
    root->addWidget(countdownLabel_);

    auto* btnRow = new QHBoxLayout();
    allowOnceBtn_ = new QPushButton(I18n::tr("confirm.btn_allow"), this);
    allowOnceBtn_->setAccessibleName(allowOnceBtn_->text());

    cancelBtn_ = new QPushButton(I18n::tr("confirm.btn_cancel"), this);
    cancelBtn_->setAccessibleName(cancelBtn_->text());
    cancelBtn_->setDefault(true);

    trustBtn_ = new QPushButton(I18n::tr("confirm.btn_trust"), this);
    trustBtn_->setAccessibleName(trustBtn_->text());
    trustBtn_->setEnabled(destination_.resolved && !destination_.normalizedPath.empty());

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
