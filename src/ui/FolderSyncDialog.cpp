#include "ui/FolderSyncDialog.h"

#include "core/FolderEntry.h"
#include "models/FolderTreeModel.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace comparito {

namespace {
enum Column {
    ColEnabled = 0,
    ColPath,
    ColAction,
    ColLeftSize,
    ColLeftDate,
    ColRightSize,
    ColRightDate,
    ColCount
};
}

FolderSyncDialog::FolderSyncDialog(const FolderEntry *root,
                                   const QString &leftRoot,
                                   const QString &rightRoot,
                                   QWidget *parent)
    : QDialog(parent),
      m_root(root),
      m_leftRoot(leftRoot),
      m_rightRoot(rightRoot) {
    setWindowTitle(tr("Synchronize Folders"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("folder-sync"),
                                   QIcon::fromTheme(QStringLiteral("view-refresh"))));
    resize(980, 560);

    auto *layout = new QVBoxLayout(this);

    auto *pathsLabel = new QLabel(
        tr("<b>Left:</b> %1<br/><b>Right:</b> %2")
            .arg(leftRoot.toHtmlEscaped(), rightRoot.toHtmlEscaped()),
        this);
    pathsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(pathsLabel);

    auto *topRow = new QHBoxLayout();
    m_modeCombo = new QComboBox(this);
    m_modeCombo->addItem(tr("Mirror Left → Right (make Right identical to Left)"),
                         static_cast<int>(FolderSyncMode::MirrorLeftToRight));
    m_modeCombo->addItem(tr("Mirror Right → Left (make Left identical to Right)"),
                         static_cast<int>(FolderSyncMode::MirrorRightToLeft));
    m_modeCombo->addItem(tr("Update Left → Right (copy new and newer files, never delete)"),
                         static_cast<int>(FolderSyncMode::UpdateLeftToRight));
    m_modeCombo->addItem(tr("Two-way: copy missing files and keep the newest version"),
                         static_cast<int>(FolderSyncMode::TwoWayMergeNewer));

    m_deleteOrphansCheck = new QCheckBox(tr("Delete files that only exist on the target"), this);
    m_deleteOrphansCheck->setToolTip(tr("Only applies to Mirror modes. Deletions cannot be undone."));

    topRow->addWidget(new QLabel(tr("Strategy:"), this));
    topRow->addWidget(m_modeCombo, 1);
    topRow->addWidget(m_deleteOrphansCheck);
    layout->addLayout(topRow);

    m_selectAllCheck = new QCheckBox(tr("Select all"), this);
    m_selectAllCheck->setChecked(true);
    layout->addWidget(m_selectAllCheck);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(ColCount);
    m_table->setHorizontalHeaderLabels({QString(),
                                        tr("Relative path"),
                                        tr("Action"),
                                        tr("Left size"),
                                        tr("Left modified"),
                                        tr("Right size"),
                                        tr("Right modified")});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(ColPath, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(ColEnabled, QHeaderView::ResizeToContents);
    m_table->setColumnWidth(ColAction, 140);
    m_table->setColumnWidth(ColLeftSize, 90);
    m_table->setColumnWidth(ColRightSize, 90);
    m_table->setColumnWidth(ColLeftDate, 140);
    m_table->setColumnWidth(ColRightDate, 140);
    layout->addWidget(m_table, 1);

    m_summaryLabel = new QLabel(this);
    layout->addWidget(m_summaryLabel);

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    auto *syncBtn = m_buttons->addButton(tr("Synchronize Now"), QDialogButtonBox::AcceptRole);
    syncBtn->setIcon(QIcon::fromTheme(QStringLiteral("dialog-ok-apply")));
    layout->addWidget(m_buttons);

    connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &FolderSyncDialog::rebuildPlan);
    connect(m_deleteOrphansCheck, &QCheckBox::toggled, this, &FolderSyncDialog::rebuildPlan);
    connect(m_selectAllCheck, &QCheckBox::toggled, this, &FolderSyncDialog::onSelectAll);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &FolderSyncDialog::executeSync);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (m_populating || !item || item->column() != ColEnabled) {
            return;
        }
        const int row = item->row();
        if (row >= 0 && row < m_items.size()) {
            m_items[row].enabled = (item->checkState() == Qt::Checked);
            updateSummary();
        }
    });

    rebuildPlan();
}

FolderSyncMode FolderSyncDialog::currentMode() const {
    return static_cast<FolderSyncMode>(m_modeCombo->currentData().toInt());
}

void FolderSyncDialog::rebuildPlan() {
    const FolderSyncMode mode = currentMode();
    const bool isMirror = (mode == FolderSyncMode::MirrorLeftToRight ||
                           mode == FolderSyncMode::MirrorRightToLeft);
    m_deleteOrphansCheck->setEnabled(isMirror);
    const bool deleteOrphans = isMirror && m_deleteOrphansCheck->isChecked();

    m_items = FolderSyncPlanner::buildPlan(m_root, m_leftRoot, m_rightRoot, mode, deleteOrphans);
    populateTable();
}

void FolderSyncDialog::populateTable() {
    m_populating = true;
    m_table->setRowCount(m_items.size());
    const bool isDark = QApplication::palette().color(QPalette::Base).lightness() < 128;

    for (int r = 0; r < m_items.size(); ++r) {
        const SyncActionItem &it = m_items[r];

        auto *chk = new QTableWidgetItem();
        chk->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        chk->setCheckState(it.enabled ? Qt::Checked : Qt::Unchecked);
        if (it.operation == SyncOperation::ConflictSkip) {
            chk->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            chk->setToolTip(tr("Both sides changed with the same timestamp; resolve manually."));
        }
        m_table->setItem(r, ColEnabled, chk);
        m_table->setItem(r, ColPath, new QTableWidgetItem(it.relativePath));

        auto *actItem = new QTableWidgetItem(FolderSyncPlanner::operationDisplayName(it.operation));
        QColor c;
        switch (it.operation) {
        case SyncOperation::DeleteLeft:
        case SyncOperation::DeleteRight:
            c = isDark ? QColor(240, 110, 110) : QColor(190, 30, 30);
            break;
        case SyncOperation::ConflictSkip:
            c = isDark ? QColor(240, 190, 90) : QColor(170, 110, 0);
            break;
        case SyncOperation::OverwriteLeftToRight:
        case SyncOperation::OverwriteRightToLeft:
            c = isDark ? QColor(130, 180, 255) : QColor(20, 90, 190);
            break;
        default:
            c = isDark ? QColor(120, 210, 140) : QColor(20, 130, 50);
            break;
        }
        actItem->setForeground(c);
        QFont f = actItem->font();
        f.setBold(true);
        actItem->setFont(f);
        m_table->setItem(r, ColAction, actItem);

        auto sizeText = [](qint64 bytes, const QDateTime &dt) {
            return dt.isValid() ? FolderTreeModel::formatFileSize(bytes) : QString();
        };
        auto dateText = [](const QDateTime &dt) {
            return dt.isValid() ? dt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : QString();
        };
        m_table->setItem(r, ColLeftSize, new QTableWidgetItem(sizeText(it.leftSize, it.leftModified)));
        m_table->setItem(r, ColLeftDate, new QTableWidgetItem(dateText(it.leftModified)));
        m_table->setItem(r, ColRightSize, new QTableWidgetItem(sizeText(it.rightSize, it.rightModified)));
        m_table->setItem(r, ColRightDate, new QTableWidgetItem(dateText(it.rightModified)));
    }
    m_populating = false;
    updateSummary();
}

void FolderSyncDialog::onSelectAll(bool checked) {
    m_populating = true;
    for (int r = 0; r < m_items.size(); ++r) {
        if (m_items[r].operation == SyncOperation::ConflictSkip) {
            continue;
        }
        m_items[r].enabled = checked;
        if (auto *it = m_table->item(r, ColEnabled)) {
            it->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
        }
    }
    m_populating = false;
    updateSummary();
}

void FolderSyncDialog::updateSummary() {
    int copies = 0;
    int deletes = 0;
    int conflicts = 0;
    for (const SyncActionItem &it : m_items) {
        if (it.operation == SyncOperation::ConflictSkip) {
            ++conflicts;
            continue;
        }
        if (!it.enabled) {
            continue;
        }
        if (it.operation == SyncOperation::DeleteLeft || it.operation == SyncOperation::DeleteRight) {
            ++deletes;
        } else {
            ++copies;
        }
    }
    if (m_items.isEmpty()) {
        m_summaryLabel->setText(tr("Nothing to synchronize with this strategy: folders are already in sync."));
    } else {
        m_summaryLabel->setText(tr("Selected: %1 copy/overwrite, %2 delete. Conflicts skipped: %3.")
                                    .arg(copies)
                                    .arg(deletes)
                                    .arg(conflicts));
    }
    for (QAbstractButton *b : m_buttons->buttons()) {
        if (m_buttons->buttonRole(b) == QDialogButtonBox::AcceptRole) {
            b->setEnabled(copies + deletes > 0);
        }
    }
}

void FolderSyncDialog::executeSync() {
    int deletes = 0;
    int total = 0;
    for (const SyncActionItem &it : m_items) {
        if (!it.enabled || it.operation == SyncOperation::ConflictSkip) {
            continue;
        }
        ++total;
        if (it.operation == SyncOperation::DeleteLeft || it.operation == SyncOperation::DeleteRight) {
            ++deletes;
        }
    }
    if (total == 0) {
        return;
    }

    const QString question = deletes > 0
                                 ? tr("Execute %1 operations, including %2 PERMANENT deletions?").arg(total).arg(deletes)
                                 : tr("Execute %1 copy/overwrite operations?").arg(total);
    if (QMessageBox::question(this, tr("Confirm synchronization"), question) != QMessageBox::Yes) {
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_result = FolderSyncPlanner::executePlan(m_items);
    QApplication::restoreOverrideCursor();
    m_executed = true;

    if (!m_result.errors.isEmpty()) {
        QMessageBox::warning(this, tr("Synchronization finished with errors"),
                             tr("Copied: %1, deleted: %2, errors: %3\n\n%4")
                                 .arg(m_result.copiedCount)
                                 .arg(m_result.deletedCount)
                                 .arg(m_result.errors.size())
                                 .arg(m_result.errors.mid(0, 12).join(QLatin1Char('\n'))));
    }
    accept();
}

} // namespace comparito
