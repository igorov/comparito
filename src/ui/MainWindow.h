#pragma once

#include <QMainWindow>

class QTabWidget;

namespace comparito {

class DiffViewerWidget;
class FileCompareWidget;
class FolderCompareWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void openFolderComparison(const QString &leftDir, const QString &rightDir);
    void openFileComparison(const QString &leftPath, const QString &rightPath);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onOpenFileInNewTab(const QString &leftPath, const QString &rightPath, const QString &title);
    void onCloseTab(int index);
    void onRefreshCurrent();
    void onNextDiff();
    void onPrevDiff();
    void onFocusFilter();
    void onShowAbout();
    void onSelectLanguage(const QString &code);

private:
    DiffViewerWidget *activeDiffViewer() const;
    void setupMenusAndShortcuts();
    void restoreWindowState();
    void saveWindowState();

    QTabWidget *m_tabs = nullptr;
    FolderCompareWidget *m_folderWidget = nullptr;
    FileCompareWidget *m_fileWidget = nullptr;
};

} // namespace comparito
