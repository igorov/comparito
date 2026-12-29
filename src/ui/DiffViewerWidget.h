#pragma once

#include "core/DiffTypes.h"
#include "core/StructuralFormatter.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QSplitter;
class QStackedWidget;
class QTimer;
class QToolButton;

namespace comparito {

class CodeDiffPane;
class DiffOverviewBar;
class ImageDiffWidget;

class DiffViewerWidget : public QWidget {
    Q_OBJECT

public:
    explicit DiffViewerWidget(QWidget *parent = nullptr);

    bool compareFiles(const QString &leftPath, const QString &rightPath, bool checkUnsaved = true);
    bool startScratchpadSession(const QString &initialLeft = QString(),
                                const QString &initialRight = QString(),
                                bool checkUnsaved = true);
    void setReadOnlySource(bool readOnlySource);
    void clearView(const QString &message = QString());

    void navigateNextDiff();
    void navigatePreviousDiff();
    void reload();

    void showSearchBar();
    void showGoToLineBar();
    void findNextMatch();
    void findPreviousMatch();
    void exportReport();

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

    bool isScratchpad() const { return m_isScratchpad; }
    bool hasActiveDiff() const { return m_isScratchpad || !m_leftPath.isEmpty() || !m_rightPath.isEmpty(); }
    bool hasUnsavedChanges() const { return m_leftDirty || m_rightDirty; }
    bool isLeftDirty() const { return m_leftDirty; }
    bool isRightDirty() const { return m_rightDirty; }
    QString leftPath() const { return m_leftPath; }
    QString rightPath() const { return m_rightPath; }
    const FileDiffResult &currentDiffResult() const { return m_result; }

signals:
    void dirtyStateChanged(bool hasUnsaved);
    void filesSaved(const QString &leftPath, const QString &rightPath);
    void externalFilePairDropped(const QString &leftPath, const QString &rightPath);

private slots:
    void onViewModeChanged(int index);
    void onNormalizeModeChanged(int index);
    void onOptionsChanged();
    void syncVerticalScroll(int value);
    void syncHorizontalScroll(int value);
    void onPaneTextEdited();
    void flushPendingTextEdits(bool reRender = true);
    void updateOverviewMetrics();
    void onSearchParametersChanged();
    void onGoToLineTriggered();
    void pasteClipboardToSide(bool leftSide);
    void applyNormalizedFormatToBuffers();

private:
    struct EditSnapshot {
        QStringList leftLines;
        QStringList rightLines;
    };

    DiffOptions currentDiffOptions() const;
    StructuralFormatMode currentNormalizeMode() const;
    bool isNormalizedPreviewActive() const;
    void recomputeTextDiff();
    void updateSyntaxHighlighters();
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
    bool m_isScratchpad = false;
    bool m_readOnlySource = false;
    bool m_isImagePair = false;
    bool m_showingHexForImage = false;
    QString m_normalizationNotice;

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
    int m_globalSearchIndex = -1;
    int m_leftSearchCount = 0;
    int m_rightSearchCount = 0;
    bool m_syncingScroll = false;

    QLabel *m_leftHeaderLabel = nullptr;
    QLabel *m_rightHeaderLabel = nullptr;
    QToolButton *m_pasteLeftBtn = nullptr;
    QToolButton *m_pasteRightBtn = nullptr;
    QToolButton *m_saveLeftBtn = nullptr;
    QToolButton *m_saveRightBtn = nullptr;

    QLabel *m_summaryLabel = nullptr;
    QLabel *m_hunkCounterLabel = nullptr;
    QComboBox *m_normalizeCombo = nullptr;
    QComboBox *m_viewModeCombo = nullptr;
    QCheckBox *m_ignoreWhitespaceCheck = nullptr;
    QToolButton *m_prevDiffBtn = nullptr;
    QToolButton *m_nextDiffBtn = nullptr;
    QToolButton *m_exportReportBtn = nullptr;

    QWidget *m_mergeBar = nullptr;
    QToolButton *m_copyHunkToRightBtn = nullptr;
    QToolButton *m_copyLinesToRightBtn = nullptr;
    QToolButton *m_copyLinesToLeftBtn = nullptr;
    QToolButton *m_copyHunkToLeftBtn = nullptr;
    QToolButton *m_applyNormalizedBtn = nullptr;
    QToolButton *m_swapScratchBtn = nullptr;
    QToolButton *m_clearScratchBtn = nullptr;
    QToolButton *m_findToggleBtn = nullptr;
    QToolButton *m_undoBtn = nullptr;
    QToolButton *m_redoBtn = nullptr;
    QToolButton *m_saveAllBtn = nullptr;

    QStackedWidget *m_stack = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QWidget *m_sideBySidePage = nullptr;
    QSplitter *m_sideBySideSplitter = nullptr;
    CodeDiffPane *m_leftPane = nullptr;
    CodeDiffPane *m_rightPane = nullptr;
    DiffOverviewBar *m_overviewBar = nullptr;
    CodeDiffPane *m_unifiedPane = nullptr;

    ImageDiffWidget *m_imageDiffWidget = nullptr;

    QWidget *m_binaryWidget = nullptr;
    QLabel *m_binarySummaryLabel = nullptr;
    QToolButton *m_switchToImageBtn = nullptr;
    QPlainTextEdit *m_binaryLeftHex = nullptr;
    QPlainTextEdit *m_binaryRightHex = nullptr;

    QWidget *m_searchBar = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QToolButton *m_searchCaseBtn = nullptr;
    QToolButton *m_searchRegexBtn = nullptr;
    QToolButton *m_searchPrevBtn = nullptr;
    QToolButton *m_searchNextBtn = nullptr;
    QLabel *m_searchCountLabel = nullptr;
    QSpinBox *m_goToLineSpin = nullptr;
    QToolButton *m_goToLineBtn = nullptr;
    QToolButton *m_closeSearchBtn = nullptr;
};

} // namespace comparito
