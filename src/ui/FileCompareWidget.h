#pragma once

#include <QString>
#include <QWidget>

class QPushButton;

namespace comparito {

class DiffViewerWidget;
class PathHistoryCombo;

class FileCompareWidget : public QWidget {
    Q_OBJECT

public:
    explicit FileCompareWidget(QWidget *parent = nullptr);

    void setFiles(const QString &leftPath, const QString &rightPath, bool autoCompare = true);
    void compareNow();
    void navigateNextDiff();
    void navigatePreviousDiff();
    DiffViewerWidget *diffViewer() const { return m_diffViewer; }

signals:
    void comparisonStarted(const QString &leftPath, const QString &rightPath);

private slots:
    void browseLeftFile();
    void browseRightFile();
    void swapFiles();

private:
    void onPathsDropped(bool leftSide, const QStringList &paths);

    PathHistoryCombo *m_leftEdit = nullptr;
    PathHistoryCombo *m_rightEdit = nullptr;
    QPushButton *m_compareBtn = nullptr;
    DiffViewerWidget *m_diffViewer = nullptr;
};

} // namespace comparito
