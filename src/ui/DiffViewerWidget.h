#pragma once

#include "core/DiffTypes.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTimer;
class QToolButton;

namespace comparito {

class CodeDiffPane;

class DiffViewerWidget : public QWidget {
    Q_OBJECT

public:
    explicit DiffViewerWidget(QWidget *parent = nullptr);

    bool compareFiles(const QString &leftPath, const QString &rightPath, bool checkUnsaved = true);
    void clearView(const QString &message = QString());

    void navigateNextDiff();
    void navigatePreviousDiff();
    void reload();

    void copyActiveHunkLeftToRight();
    void copyActiveHunkRightToLeft();
    void copySelectedLinesLeftToRight();
    void copySelectedLinesRightToLeft();
    void copyHunk(int hunkIndex, MergeDirection direction);

    void undoEdit();
    void redoEdit();
    bool saveAllModified();
    bool saveLeft();
    bool saveRight();
    bool confirmSaveOrDiscard();

    bool hasActiveDiff() const { return !m_leftPath.isEmpty() || !m_rightPath.isEmpty(); }
    bool hasUnsavedChanges() const { return m_leftDirty || m_rightDirty; }
    bool isLeftDirty() const { return m_leftDirty; }
    bool isRightDirty() const { return m_rightDirty; }
    QString leftPath() const { return m_leftPath; }
    QString rightPath() const { return m_rightPath; }

signals:
    void dirtyStateChanged(bool hasUnsaved);
    void filesSaved(const QString &leftPath, const QString &rightPath);

private slots:
    void onViewModeChanged(int index);
    void onOptionsChanged();
    void syncVerticalScroll(int value);
    void syncHorizontalScroll(int value);
    void onPaneTextEdited();
    void flushPendingTextEdits(bool reRender = true);

private:
    struct EditSnapshot {
        QStringList leftLines;
        QStringList rightLines;
    };

    DiffOptions currentDiffOptions() const;
    void recomputeTextDiff();
    void pushUndoSnapshot();
    void applyRowRangeTransfer(int startRow, int endRow, MergeDirection direction);
    int resolveActiveOrCursorHunk(CodeDiffPane *preferredPane = nullptr) const;
    bool resolveSelectedDiffRange(CodeDiffPane *preferredPane, int &startRowOut, int &endRowOut) const;
    bool saveSide(bool leftSide);
    void updateDirtyStateAndControls();
    void updateHeaderLabels();

    void renderResult(bool resetScroll = true);
    void renderSideBySide(bool resetScroll = true);
    void renderUnified();
    void renderBinary();
    void updateNavigationControls();
    static QString formatHexDump(const QByteArray &data, qint64 baseOffset);

    QString m_leftPath;
    QString m_rightPath;
    FileDiffResult m_result;

    QStringList m_leftLines;
    QStringList m_rightLines;
    QStringList m_savedLeftLines;
    QStringList m_savedRightLines;
    bool m_savedLeftExisted = false;
    bool m_savedRightExisted = false;
    bool m_leftCrLf = false;
    bool m_rightCrLf = false;
    bool m_leftTrailingNewline = true;
    bool m_rightTrailingNewline = true;
    bool m_leftDirty = false;
    bool m_rightDirty = false;

    QVector<EditSnapshot> m_undoStack;
    QVector<EditSnapshot> m_redoStack;
    QTimer *m_recompareTimer = nullptr;
    CodeDiffPane *m_lastEditedPane = nullptr;

    int m_currentHunkIndex = -1;
    bool m_syncingScroll = false;

    QLabel *m_leftHeaderLabel = nullptr;
    QLabel *m_rightHeaderLabel = nullptr;
    QToolButton *m_saveLeftBtn = nullptr;
    QToolButton *m_saveRightBtn = nullptr;

    QLabel *m_summaryLabel = nullptr;
    QLabel *m_hunkCounterLabel = nullptr;
    QComboBox *m_viewModeCombo = nullptr;
    QCheckBox *m_ignoreWhitespaceCheck = nullptr;
    QToolButton *m_prevDiffBtn = nullptr;
    QToolButton *m_nextDiffBtn = nullptr;

    QWidget *m_mergeBar = nullptr;
    QToolButton *m_copyHunkToRightBtn = nullptr;
    QToolButton *m_copyLinesToRightBtn = nullptr;
    QToolButton *m_copyLinesToLeftBtn = nullptr;
    QToolButton *m_copyHunkToLeftBtn = nullptr;
    QToolButton *m_undoBtn = nullptr;
    QToolButton *m_redoBtn = nullptr;
    QToolButton *m_saveAllBtn = nullptr;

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
