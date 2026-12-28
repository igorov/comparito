#pragma once

#include <QString>
#include <QWidget>

class QLineEdit;
class QPushButton;

namespace comparito {

class DiffViewerWidget;

class FileCompareWidget : public QWidget {
    Q_OBJECT

public:
    explicit FileCompareWidget(QWidget *parent = nullptr);

    void setFiles(const QString &leftPath, const QString &rightPath, bool autoCompare = true);
    void compareNow();
    void navigateNextDiff();
    void navigatePreviousDiff();
    DiffViewerWidget *diffViewer() const { return m_diffViewer; }

private slots:
    void browseLeftFile();
    void browseRightFile();
    void swapFiles();

private:
    QLineEdit *m_leftEdit = nullptr;
    QLineEdit *m_rightEdit = nullptr;
    QPushButton *m_compareBtn = nullptr;
    DiffViewerWidget *m_diffViewer = nullptr;
};

} // namespace comparito
