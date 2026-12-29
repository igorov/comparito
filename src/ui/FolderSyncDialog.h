#pragma once

#include "core/FolderSyncPlanner.h"

#include <QDialog>
#include <QVector>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QTableWidget;

namespace comparito {

struct FolderEntry;

class FolderSyncDialog : public QDialog {
    Q_OBJECT

public:
    FolderSyncDialog(const FolderEntry *root,
                     const QString &leftRoot,
                     const QString &rightRoot,
                     QWidget *parent = nullptr);

    SyncExecutionResult executionResult() const { return m_result; }
    bool didExecute() const { return m_executed; }

private slots:
    void rebuildPlan();
    void onSelectAll(bool checked);
    void executeSync();

private:
    void populateTable();
    void updateSummary();
    FolderSyncMode currentMode() const;

    const FolderEntry *m_root = nullptr;
    QString m_leftRoot;
    QString m_rightRoot;
    QVector<SyncActionItem> m_items;
    SyncExecutionResult m_result;
    bool m_executed = false;
    bool m_populating = false;

    QComboBox *m_modeCombo = nullptr;
    QCheckBox *m_deleteOrphansCheck = nullptr;
    QCheckBox *m_selectAllCheck = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_summaryLabel = nullptr;
    QDialogButtonBox *m_buttons = nullptr;
};

} // namespace comparito
