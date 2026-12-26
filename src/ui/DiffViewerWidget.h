#pragma once

#include "core/DiffTypes.h"

#include <QString>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QToolButton;

namespace comparito {

class CodeDiffPane;

class DiffViewerWidget : public QWidget {
    Q_OBJECT

public:
    explicit DiffViewerWidget(QWidget *parent = nullptr);

    void compareFiles(const QString &leftPath, const QString &rightPath);
    void clearView(const QString &message = QString());

    void navigateNextDiff();
    void navigatePreviousDiff();
    void reload();

    bool hasActiveDiff() const { return !m_leftPath.isEmpty() || !m_rightPath.isEmpty(); }
    QString leftPath() const { return m_leftPath; }
    QString rightPath() const { return m_rightPath; }

private slots:
    void onViewModeChanged(int index);
    void onOptionsChanged();
    void syncVerticalScroll(int value);
    void syncHorizontalScroll(int value);

private:
    void renderResult();
    void renderSideBySide();
    void renderUnified();
    void renderBinary();
    void updateNavigationControls();
    static QString formatHexDump(const QByteArray &data, qint64 baseOffset);

    QString m_leftPath;
    QString m_rightPath;
    FileDiffResult m_result;
    int m_currentHunkIndex = -1;
    bool m_syncingScroll = false;

    QLabel *m_leftHeaderLabel = nullptr;
    QLabel *m_rightHeaderLabel = nullptr;
    QLabel *m_summaryLabel = nullptr;
    QLabel *m_hunkCounterLabel = nullptr;
    QComboBox *m_viewModeCombo = nullptr;
    QCheckBox *m_ignoreWhitespaceCheck = nullptr;
    QToolButton *m_prevDiffBtn = nullptr;
    QToolButton *m_nextDiffBtn = nullptr;

    QStackedWidget *m_stack = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QSplitter *m_sideBySideSplitter = nullptr;
    CodeDiffPane *m_leftPane = nullptr;
    CodeDiffPane *m_rightPane = nullptr;
    CodeDiffPane *m_unifiedPane = nullptr;

    QWidget *m_binaryWidget = nullptr;
    QLabel *m_binarySummaryLabel = nullptr;
    QPlainTextEdit *m_binaryLeftHex = nullptr;
    QPlainTextEdit *m_binaryRightHex = nullptr;
};

} // namespace comparito
