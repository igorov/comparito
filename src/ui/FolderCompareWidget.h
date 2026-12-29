#pragma once

#include "core/FolderComparator.h"

#include <QString>
#include <QWidget>

#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSplitter;
class QThread;
class QToolButton;
class QTreeView;

namespace comparito {

class DiffViewerWidget;
class FolderFilterProxyModel;
class FolderTreeModel;

class FolderCompareWidget : public QWidget {
    Q_OBJECT

public:
    explicit FolderCompareWidget(QWidget *parent = nullptr);
    ~FolderCompareWidget() override;

    void setPaths(const QString &leftDir, const QString &rightDir, bool autoCompare = true);
    void startComparison();
    void cancelComparison();
    void focusSearch();

    void navigateNextDiff();
    void navigatePreviousDiff();

    QString leftRoot() const;
    QString rightRoot() const;
    QSplitter *mainSplitter() const { return m_splitter; }
    DiffViewerWidget *diffViewer() const { return m_diffViewer; }
    void refreshSavedPaths(const QString &leftPath, const QString &rightPath);

signals:
    void openFileInNewTabRequested(const QString &leftPath, const QString &rightPath, const QString &title);
    void statusMessageRequested(const QString &message);

private slots:
    void browseLeftFolder();
    void browseRightFolder();
    void swapFolders();
    void onCompareOrCancelClicked();
    void onSelectionChanged(const QModelIndex &current, const QModelIndex &previous);
    void onTreeDoubleClicked(const QModelIndex &proxyIndex);
    void onContextMenuRequested(const QPoint &pos);
    void onScanProgress(int scanned, const QString &relativePath);
    void onComparisonFinished();
    void syncVerticalScroll(int value);
    void onTreeExpanded(const QModelIndex &proxyIndex);
    void onTreeCollapsed(const QModelIndex &proxyIndex);

private:
    void configureTreeColumns();
    void updateFilterBadges();
    void updatePaneHeaders();
    void setBusy(bool busy);
    void copyFileSide(FolderEntry *entry, bool leftToRight);
    void showEntryDetail(FolderEntry *entry);
    void refreshEntryAfterSave(FolderEntry *entry);
    QString resolvedEntryPath(const FolderEntry *entry, bool leftSide) const;
    FolderCompareOptions buildOptions() const;

    QLineEdit *m_leftEdit = nullptr;
    QLineEdit *m_rightEdit = nullptr;
    QPushButton *m_compareBtn = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QLineEdit *m_ignoreEdit = nullptr;

    QToolButton *m_filterModifiedBtn = nullptr;
    QToolButton *m_filterLeftOnlyBtn = nullptr;
    QToolButton *m_filterRightOnlyBtn = nullptr;
    QToolButton *m_filterIdenticalBtn = nullptr;
    QLineEdit *m_searchEdit = nullptr;

    QProgressBar *m_progressBar = nullptr;
    QLabel *m_statusLabel = nullptr;

    QLabel *m_leftPaneHeader = nullptr;
    QLabel *m_rightPaneHeader = nullptr;

    QSplitter *m_splitter = nullptr;
    QSplitter *m_treesSplitter = nullptr;
    QTreeView *m_leftTreeView = nullptr;
    QTreeView *m_rightTreeView = nullptr;
    FolderTreeModel *m_model = nullptr;
    FolderFilterProxyModel *m_proxy = nullptr;
    DiffViewerWidget *m_diffViewer = nullptr;
    FolderEntry *m_activeEntry = nullptr;

    bool m_syncingScroll = false;
    bool m_syncingExpand = false;
    bool m_syncingSelection = false;

    QThread *m_workerThread = nullptr;
    FolderComparator *m_comparator = nullptr;
    FolderCompareResult m_pendingResult;
    bool m_isBusy = false;
};

} // namespace comparito
