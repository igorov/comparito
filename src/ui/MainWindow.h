#pragma once

#include <QMainWindow>

class QMenu;
class QTabWidget;

namespace comparito {

class DiffViewerWidget;
class FileCompareWidget;
class FolderCompareWidget;
class ThreeWayMergeWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void openFolderComparison(const QString &leftDir, const QString &rightDir);
    void openFileComparison(const QString &leftPath, const QString &rightPath);
    DiffViewerWidget *openScratchpad(const QString &initialLeft = QString(),
                                     const QString &initialRight = QString());
    ThreeWayMergeWidget *openThreeWayMerge(const QString &localPath = QString(),
                                           const QString &basePath = QString(),
                                           const QString &remotePath = QString(),
                                           const QString &outputPath = QString());

    void setMergeExitMode(bool enabled) { m_mergeExitMode = enabled; }
    bool lastMergeSaved() const { return m_lastMergeSaved; }

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void onOpenFileInNewTab(const QString &leftPath, const QString &rightPath, const QString &title);
    void onCloseTab(int index);
    void onRefreshCurrent();
    void onNextDiff();
    void onPrevDiff();
    void onContextualFind();
    void onFocusFilter();
    void onGoToLine();
    void onExportReport();
    void onShowGitIntegration();
    void onShowAbout();
    void onSelectLanguage(const QString &code);

private:
    DiffViewerWidget *activeDiffViewer() const;
    ThreeWayMergeWidget *activeMergeWidget() const;
    void recordRecentPair(const QString &kind, const QString &leftPath, const QString &rightPath);
    void rebuildRecentMenu();
    void setupMenusAndShortcuts();
    void setupTabCornerButtons();
    void restoreWindowState();
    void saveWindowState();

    QTabWidget *m_tabs = nullptr;
    QMenu *m_recentMenu = nullptr;
    FolderCompareWidget *m_folderWidget = nullptr;
    FileCompareWidget *m_fileWidget = nullptr;

    bool m_mergeExitMode = false;
    bool m_lastMergeSaved = false;
    int m_scratchpadCounter = 0;
};

} // namespace comparito
