#include "ui/HistoryWidget.h"

#include "ui/I18n.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QVBoxLayout>

namespace csg::ui {

HistoryWidget::HistoryWidget(storage::EventRepository& repo, QWidget* parent)
    : QWidget(parent), repo_(repo) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    auto* toolbar = new QHBoxLayout();
    filterLabel_ = new QLabel(this);
    toolbar->addWidget(filterLabel_);

    filterCombo_ = new QComboBox(this);
    filterCombo_->addItem("", "all");
    filterCombo_->addItem("", "critical");
    filterCombo_->addItem("", "warning");
    filterCombo_->addItem("", "unknown");
    toolbar->addWidget(filterCombo_);

    toolbar->addStretch();

    refreshBtn_ = new QPushButton(this);
    clearBtn_ = new QPushButton(this);
    toolbar->addWidget(refreshBtn_);
    toolbar->addWidget(clearBtn_);
    root->addLayout(toolbar);

    table_ = new QTableWidget(0, 7, this);
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setAlternatingRowColors(true);
    root->addWidget(table_);

    connect(filterCombo_, &QComboBox::currentIndexChanged, this, &HistoryWidget::onFilterChanged);
    connect(refreshBtn_, &QPushButton::clicked, this, &HistoryWidget::refresh);
    connect(clearBtn_, &QPushButton::clicked, this, &HistoryWidget::onClearClicked);

    retranslateUi();
    refresh();
}

void HistoryWidget::retranslateUi() {
    filterLabel_->setText(I18n::tr("hist.filter"));
    filterCombo_->setItemText(0, I18n::tr("hist.filter_all"));
    filterCombo_->setItemText(1, I18n::tr("hist.filter_critical"));
    filterCombo_->setItemText(2, I18n::tr("hist.filter_warning"));
    filterCombo_->setItemText(3, I18n::tr("hist.filter_unknown"));
    refreshBtn_->setText(I18n::tr("hist.refresh"));
    clearBtn_->setText(I18n::tr("hist.clear"));
    table_->setHorizontalHeaderLabels({
        I18n::tr("hist.col_time"),
        I18n::tr("hist.col_risk"),
        I18n::tr("hist.col_score"),
        I18n::tr("hist.col_dest"),
        I18n::tr("hist.col_decision"),
        I18n::tr("hist.col_enforce"),
        I18n::tr("hist.col_details")
    });
}

void HistoryWidget::refresh() {
    cachedEvents_ = repo_.recentEvents(200);
    populateTable();
}

void HistoryWidget::onFilterChanged() {
    populateTable();
}

void HistoryWidget::populateTable() {
    const QString filterKey = filterCombo_->currentData().toString();
    table_->setRowCount(0);

    for (const auto& ev : cachedEvents_) {
        if (filterKey == "critical" && ev.riskLevel != "Critical") continue;
        if (filterKey == "warning" && ev.riskLevel != "Warning") continue;
        if (filterKey == "unknown" && ev.riskLevel != "Unknown" && ev.riskLevel != "Unsupported") continue;

        const int row = table_->rowCount();
        table_->insertRow(row);
        table_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(ev.createdAtUtc)));
        table_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(ev.riskLevel)));
        table_->setItem(row, 2, new QTableWidgetItem(QString::number(ev.riskScore)));
        table_->setItem(row, 3, new QTableWidgetItem(QString::fromStdString(ev.destinationName.empty() ? "-" : ev.destinationName)));
        table_->setItem(row, 4, new QTableWidgetItem(QString::fromStdString(ev.decision)));
        table_->setItem(row, 5, new QTableWidgetItem(QString::fromStdString(ev.enforcementStatus)));
        table_->setItem(row, 6, new QTableWidgetItem(QString::fromStdString(ev.detailsRedacted)));
    }
}

void HistoryWidget::onClearClicked() {
    const auto reply = QMessageBox::question(
        this,
        I18n::tr("hist.clear_title"),
        I18n::tr("hist.clear_confirm"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (reply == QMessageBox::Yes) {
        if (repo_.clearHistory()) {
            refresh();
            emit historyCleared();
        }
    }
}

} // namespace csg::ui
