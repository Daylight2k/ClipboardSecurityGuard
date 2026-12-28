#pragma once

#include "storage/EventRepository.h"

#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QWidget>

#include <vector>

namespace csg::ui {

class HistoryWidget : public QWidget {
    Q_OBJECT

public:
    explicit HistoryWidget(storage::EventRepository& repo, QWidget* parent = nullptr);

public slots:
    void refresh();
    void retranslateUi();

signals:
    void historyCleared();

private slots:
    void onClearClicked();
    void onFilterChanged();

private:
    void populateTable();

    storage::EventRepository& repo_;
    QLabel* titleLabel_ = nullptr;
    QLabel* filterLabel_ = nullptr;
    QComboBox* filterCombo_ = nullptr;
    QPushButton* refreshBtn_ = nullptr;
    QPushButton* clearBtn_ = nullptr;
    QTableWidget* table_ = nullptr;
    std::vector<storage::SecurityEventRecord> cachedEvents_;
};

} // namespace csg::ui
