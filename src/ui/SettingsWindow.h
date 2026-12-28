#pragma once

#include "enforcement/PasteCoordinator.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>

#include <vector>

namespace csg::ui {

class SettingsWindow : public QWidget {
    Q_OBJECT

public:
    explicit SettingsWindow(
        enforcement::PasteCoordinator& coordinator,
        QWidget* parent = nullptr);

    void selectTab(int index);
    void reloadFromCoordinator();
    void retranslateUi();

signals:
    void languageChanged();
    void closeRequested();

private slots:
    void onSaveClicked();
    void onAddTrustedAppClicked();
    void onRemoveTrustedAppClicked();
    void onClearHistoryClicked();
    void onRunLocalTestClicked();

private:
    void buildGeneralTab();
    void buildTrustedAppsTab();
    void buildRulesTab();
    void buildDomainsTab();
    void buildHistoryTab();
    void buildDiagnosticsTab();

    void refreshTrustedAppsTable();
    void applyWindowsAutoStart(bool enabled);

    void addTabPage(QWidget* page);

    enforcement::PasteCoordinator& coordinator_;

    QPushButton* backBtn_ = nullptr;
    QScrollArea* tabScroll_ = nullptr;
    QObject* tabDragFilter_ = nullptr;
    QWidget* tabBarHost_ = nullptr;
    QButtonGroup* tabButtonsGroup_ = nullptr;
    std::vector<QPushButton*> tabButtons_;
    QStackedWidget* pagesStack_ = nullptr;
    QDialogButtonBox* buttonBox_ = nullptr;

    // General & Policy
    QLabel* languageLabel_ = nullptr;
    QComboBox* languageCombo_ = nullptr;
    QLabel* protectionModeLabel_ = nullptr;
    QComboBox* protectionModeCombo_ = nullptr;
    QCheckBox* startWithWindowsCheck_ = nullptr;
    QCheckBox* startMonitoringCheck_ = nullptr;
    QCheckBox* trayNotificationsCheck_ = nullptr;
    QCheckBox* unknownIsExternalCheck_ = nullptr;
    QLabel* warnActionLabel_ = nullptr;
    QComboBox* warningActionCombo_ = nullptr;
    QLabel* critActionLabel_ = nullptr;
    QComboBox* criticalActionCombo_ = nullptr;
    QLabel* ttlLabel_ = nullptr;
    QSpinBox* approvalTtlSpin_ = nullptr;
    QLabel* ttlUnitLabel_ = nullptr;
    QLabel* maxTextLabel_ = nullptr;
    QSpinBox* maxTextKbSpin_ = nullptr;
    QLabel* maxTextUnitLabel_ = nullptr;
    QLabel* safeMaxLabel_ = nullptr;
    QSpinBox* safeMaxScoreSpin_ = nullptr;
    QLabel* safeMaxUnitLabel_ = nullptr;
    QLabel* warnMaxLabel_ = nullptr;
    QSpinBox* warningMaxScoreSpin_ = nullptr;
    QLabel* warnMaxUnitLabel_ = nullptr;

    // Trusted Apps
    QLabel* trustedWarnLabel_ = nullptr;
    QTableWidget* trustedAppsTable_ = nullptr;
    QPushButton* addTrustedBtn_ = nullptr;
    QPushButton* removeTrustedBtn_ = nullptr;

    // Detection Rules
    QTableWidget* rulesTable_ = nullptr;

    // Internal Domains & Markers
    QLabel* dnsSuffixesLabel_ = nullptr;
    QPlainTextEdit* dnsSuffixesEdit_ = nullptr;
    QLabel* internalDomainsLabel_ = nullptr;
    QPlainTextEdit* internalDomainsEdit_ = nullptr;
    QLabel* confidentialMarkersLabel_ = nullptr;
    QPlainTextEdit* confidentialMarkersEdit_ = nullptr;
    QLabel* criticalKeywordsLabel_ = nullptr;
    QPlainTextEdit* criticalKeywordsEdit_ = nullptr;
    QLabel* repoPathsLabel_ = nullptr;
    QPlainTextEdit* repoPathsEdit_ = nullptr;

    // History
    QCheckBox* historyEnabledCheck_ = nullptr;
    QLabel* retentionLabel_ = nullptr;
    QComboBox* retentionCombo_ = nullptr;
    QLabel* privacyNoteLabel_ = nullptr;
    QPushButton* clearHistoryBtn_ = nullptr;

    // Diagnostics & Test
    QLabel* diagStatusLabel_ = nullptr;
    QLabel* diagLimitsLabel_ = nullptr;
    QLabel* diagSandboxLabel_ = nullptr;
    QPlainTextEdit* testInputEdit_ = nullptr;
    QPushButton* runTestBtn_ = nullptr;
    QPlainTextEdit* testOutputEdit_ = nullptr;
};

} // namespace csg::ui
