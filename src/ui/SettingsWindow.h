#pragma once

#include "enforcement/PasteCoordinator.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTimer>

#include <string>
#include <unordered_map>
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
    void persistSettings();
    void scheduleAutoSave();
    void onAddTrustedAppClicked();
    void onRemoveTrustedAppClicked();
    void onClearHistoryClicked();
    void onRunLocalTestClicked();

private:
    void buildGeneralTab();
    void buildTrustedAppsTab();
    void buildRulesTab();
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
    QTimer autoSaveTimer_;
    bool loading_ = false;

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

    // Trusted Apps
    QLabel* trustedWarnLabel_ = nullptr;
    QTableWidget* trustedAppsTable_ = nullptr;
    QPushButton* addTrustedBtn_ = nullptr;
    QPushButton* removeTrustedBtn_ = nullptr;

    // Merged Rules & Keywords tab
    QLabel* critSectionBadge_ = nullptr;
    QLabel* critSectionDesc_ = nullptr;
    QLabel* critPatternsLabel_ = nullptr;
    QPlainTextEdit* criticalPatternsEdit_ = nullptr;

    QLabel* warnSectionBadge_ = nullptr;
    QLabel* warnSectionDesc_ = nullptr;
    QLabel* warnPatternsLabel_ = nullptr;
    QPlainTextEdit* warningPatternsEdit_ = nullptr;

    std::unordered_map<std::string, QCheckBox*> ruleCheckboxes_;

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
