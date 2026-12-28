#include "ui/DiffViewerWidget.h"

#include "core/DiffEngine.h"
#include "models/FolderTreeModel.h"
#include "ui/CodeDiffPane.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace comparito {

namespace {
constexpr int kMaxUndoSnapshots = 100;
}

DiffViewerWidget::DiffViewerWidget(QWidget *parent)
    : QWidget(parent) {
    m_recompareTimer = new QTimer(this);
    m_recompareTimer->setSingleShot(true);
    m_recompareTimer->setInterval(350);
    connect(m_recompareTimer, &QTimer::timeout, this, [this]() {
        flushPendingTextEdits(true);
    });

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(3);

    // Row 1: Summary, view mode, whitespace option, hunk navigation
    auto *toolbarLayout = new QHBoxLayout();
    toolbarLayout->setContentsMargins(6, 4, 6, 0);

    m_summaryLabel = new QLabel(tr("Select a file to view differences."), this);
    m_summaryLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_summaryLabel->setMinimumWidth(0);
    QFont summaryFont = m_summaryLabel->font();
    summaryFont.setBold(true);
    m_summaryLabel->setFont(summaryFont);

    m_viewModeCombo = new QComboBox(this);
    m_viewModeCombo->addItem(tr("Side by side"));
    m_viewModeCombo->addItem(tr("Unified"));

    m_ignoreWhitespaceCheck = new QCheckBox(tr("Ignore whitespace"), this);

    m_prevDiffBtn = new QToolButton(this);
    m_prevDiffBtn->setIcon(QIcon::fromTheme(QStringLiteral("go-up")));
    m_prevDiffBtn->setText(tr("Previous"));
    m_prevDiffBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_prevDiffBtn->setToolTip(tr("Previous difference (Shift+F7)"));

    m_hunkCounterLabel = new QLabel(QStringLiteral("0 / 0"), this);
    m_hunkCounterLabel->setMinimumWidth(52);
    m_hunkCounterLabel->setAlignment(Qt::AlignCenter);

    m_nextDiffBtn = new QToolButton(this);
    m_nextDiffBtn->setIcon(QIcon::fromTheme(QStringLiteral("go-down")));
    m_nextDiffBtn->setText(tr("Next"));
    m_nextDiffBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_nextDiffBtn->setToolTip(tr("Next difference (F7)"));

    toolbarLayout->addWidget(m_summaryLabel, 1);
    toolbarLayout->addWidget(m_ignoreWhitespaceCheck);
    toolbarLayout->addWidget(m_viewModeCombo);
    toolbarLayout->addSpacing(8);
    toolbarLayout->addWidget(m_prevDiffBtn);
    toolbarLayout->addWidget(m_hunkCounterLabel);
    toolbarLayout->addWidget(m_nextDiffBtn);
    mainLayout->addLayout(toolbarLayout);

    // Row 2: Interactive merge (block / selected lines), Undo/Redo, and Save bar
    m_mergeBar = new QWidget(this);
    auto *mergeLayout = new QHBoxLayout(m_mergeBar);
    mergeLayout->setContentsMargins(6, 0, 6, 2);
    mergeLayout->setSpacing(4);

    auto makeBarBtn = [this](const QString &text, const QString &iconName, const QString &tip) {
        auto *btn = new QToolButton(m_mergeBar);
        if (!iconName.isEmpty()) {
            btn->setIcon(QIcon::fromTheme(iconName));
        }
        btn->setText(text);
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setToolTip(tip);
        btn->setEnabled(false);
        return btn;
    };

    m_copyHunkToRightBtn = makeBarBtn(
        tr("Copy Block →"),
        QString(),
        tr("Copy active difference block from Left to Right (Alt+Right)"));

    m_copyLinesToRightBtn = makeBarBtn(
        tr("Copy Lines →"),
        QString(),
        tr("Copy only selected differing line(s) from Left to Right (Alt+Shift+Right)"));

    m_copyLinesToLeftBtn = makeBarBtn(
        tr("← Copy Lines"),
        QString(),
        tr("Copy only selected differing line(s) from Right to Left (Alt+Shift+Left)"));

    m_copyHunkToLeftBtn = makeBarBtn(
        tr("← Copy Block"),
        QString(),
        tr("Copy active difference block from Right to Left (Alt+Left)"));

    m_undoBtn = makeBarBtn(
        tr("Undo"),
        QStringLiteral("edit-undo"),
        tr("Undo edit or line transfer (Ctrl+Z)"));

    m_redoBtn = makeBarBtn(
        tr("Redo"),
        QStringLiteral("edit-redo"),
        tr("Redo edit or line transfer (Ctrl+Shift+Z)"));

    m_saveAllBtn = makeBarBtn(
        tr("Save"),
        QStringLiteral("document-save"),
        tr("Save modified files to disk (Ctrl+S)"));

    mergeLayout->addWidget(m_copyHunkToRightBtn);
    mergeLayout->addWidget(m_copyLinesToRightBtn);
    mergeLayout->addSpacing(6);
    mergeLayout->addWidget(m_copyLinesToLeftBtn);
    mergeLayout->addWidget(m_copyHunkToLeftBtn);
    mergeLayout->addStretch(1);
    mergeLayout->addWidget(m_undoBtn);
    mergeLayout->addWidget(m_redoBtn);
    mergeLayout->addWidget(m_saveAllBtn);
    mainLayout->addWidget(m_mergeBar);

    // View stack: empty, side-by-side, unified, binary
    m_stack = new QStackedWidget(this);

    m_emptyLabel = new QLabel(tr("No file selected."), this);
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setWordWrap(true);
    m_stack->addWidget(m_emptyLabel);

    // Page 1: Side-by-side editable panes
    m_sideBySideSplitter = new QSplitter(Qt::Horizontal, this);

    auto *leftContainer = new QWidget(this);
    leftContainer->setMinimumWidth(0);
    auto *leftLayout = new QVBoxLayout(leftContainer);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(2);

    auto *leftHeaderRow = new QHBoxLayout();
    leftHeaderRow->setContentsMargins(6, 2, 4, 2);
    leftHeaderRow->setSpacing(4);
    m_leftHeaderLabel = new QLabel(tr("Left"), this);
    m_leftHeaderLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_leftHeaderLabel->setMinimumWidth(0);
    m_leftHeaderLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_saveLeftBtn = new QToolButton(this);
    m_saveLeftBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-save")));
    m_saveLeftBtn->setText(tr("Save"));
    m_saveLeftBtn->setToolTip(tr("Save left file"));
    m_saveLeftBtn->setEnabled(false);
    leftHeaderRow->addWidget(m_leftHeaderLabel, 1);
    leftHeaderRow->addWidget(m_saveLeftBtn);

    m_leftPane = new CodeDiffPane(CodeDiffPane::Side::Left, this);
    leftLayout->addLayout(leftHeaderRow);
    leftLayout->addWidget(m_leftPane, 1);

    auto *rightContainer = new QWidget(this);
    rightContainer->setMinimumWidth(0);
    auto *rightLayout = new QVBoxLayout(rightContainer);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(2);

    auto *rightHeaderRow = new QHBoxLayout();
    rightHeaderRow->setContentsMargins(6, 2, 4, 2);
    rightHeaderRow->setSpacing(4);
    m_rightHeaderLabel = new QLabel(tr("Right"), this);
    m_rightHeaderLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_rightHeaderLabel->setMinimumWidth(0);
    m_rightHeaderLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_saveRightBtn = new QToolButton(this);
    m_saveRightBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-save")));
    m_saveRightBtn->setText(tr("Save"));
    m_saveRightBtn->setToolTip(tr("Save right file"));
    m_saveRightBtn->setEnabled(false);
    rightHeaderRow->addWidget(m_rightHeaderLabel, 1);
    rightHeaderRow->addWidget(m_saveRightBtn);

    m_rightPane = new CodeDiffPane(CodeDiffPane::Side::Right, this);
    rightLayout->addLayout(rightHeaderRow);
    rightLayout->addWidget(m_rightPane, 1);

    m_sideBySideSplitter->addWidget(leftContainer);
    m_sideBySideSplitter->addWidget(rightContainer);
    m_sideBySideSplitter->setStretchFactor(0, 1);
    m_sideBySideSplitter->setStretchFactor(1, 1);
    m_sideBySideSplitter->setSizes({1, 1});
    m_stack->addWidget(m_sideBySideSplitter);

    // Page 2: Unified view (read-only)
    m_unifiedPane = new CodeDiffPane(CodeDiffPane::Side::Unified, this);
    m_stack->addWidget(m_unifiedPane);

    // Page 3: Binary comparison
    m_binaryWidget = new QWidget(this);
    auto *binLayout = new QVBoxLayout(m_binaryWidget);
    m_binarySummaryLabel = new QLabel(m_binaryWidget);
    m_binarySummaryLabel->setWordWrap(true);
    m_binarySummaryLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    binLayout->addWidget(m_binarySummaryLabel);

    auto *hexSplitter = new QSplitter(Qt::Horizontal, m_binaryWidget);
    const QFont fixedFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);

    auto *binLeftBox = new QWidget(hexSplitter);
    auto *binLeftLayout = new QVBoxLayout(binLeftBox);
    binLeftLayout->setContentsMargins(0, 0, 0, 0);
    binLeftLayout->addWidget(new QLabel(tr("Left Hex Dump:"), binLeftBox));
    m_binaryLeftHex = new QPlainTextEdit(binLeftBox);
    m_binaryLeftHex->setReadOnly(true);
    m_binaryLeftHex->setFont(fixedFont);
    binLeftLayout->addWidget(m_binaryLeftHex, 1);

    auto *binRightBox = new QWidget(hexSplitter);
    auto *binRightLayout = new QVBoxLayout(binRightBox);
    binRightLayout->setContentsMargins(0, 0, 0, 0);
    binRightLayout->addWidget(new QLabel(tr("Right Hex Dump:"), binRightBox));
    m_binaryRightHex = new QPlainTextEdit(binRightBox);
    m_binaryRightHex->setReadOnly(true);
    m_binaryRightHex->setFont(fixedFont);
    binRightLayout->addWidget(m_binaryRightHex, 1);

    hexSplitter->addWidget(binLeftBox);
    hexSplitter->addWidget(binRightBox);
    binLayout->addWidget(hexSplitter, 1);
    m_stack->addWidget(m_binaryWidget);

    mainLayout->addWidget(m_stack, 1);

    // Connections
    connect(m_viewModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &DiffViewerWidget::onViewModeChanged);
    connect(m_ignoreWhitespaceCheck, &QCheckBox::toggled,
            this, &DiffViewerWidget::onOptionsChanged);
    connect(m_prevDiffBtn, &QToolButton::clicked,
            this, &DiffViewerWidget::navigatePreviousDiff);
    connect(m_nextDiffBtn, &QToolButton::clicked,
            this, &DiffViewerWidget::navigateNextDiff);

    connect(m_copyHunkToRightBtn, &QToolButton::clicked,
            this, &DiffViewerWidget::copyActiveHunkLeftToRight);
    connect(m_copyHunkToLeftBtn, &QToolButton::clicked,
            this, &DiffViewerWidget::copyActiveHunkRightToLeft);
    connect(m_copyLinesToRightBtn, &QToolButton::clicked,
            this, &DiffViewerWidget::copySelectedLinesLeftToRight);
    connect(m_copyLinesToLeftBtn, &QToolButton::clicked,
            this, &DiffViewerWidget::copySelectedLinesRightToLeft);

    connect(m_undoBtn, &QToolButton::clicked, this, &DiffViewerWidget::undoEdit);
    connect(m_redoBtn, &QToolButton::clicked, this, &DiffViewerWidget::redoEdit);
    connect(m_saveAllBtn, &QToolButton::clicked, this, &DiffViewerWidget::saveAllModified);
    connect(m_saveLeftBtn, &QToolButton::clicked, this, &DiffViewerWidget::saveLeft);
    connect(m_saveRightBtn, &QToolButton::clicked, this, &DiffViewerWidget::saveRight);

    connect(m_leftPane, &CodeDiffPane::userTextEdited, this, &DiffViewerWidget::onPaneTextEdited);
    connect(m_rightPane, &CodeDiffPane::userTextEdited, this, &DiffViewerWidget::onPaneTextEdited);
    connect(m_leftPane, &CodeDiffPane::selectionChanged, this, &DiffViewerWidget::updateNavigationControls);
    connect(m_rightPane, &CodeDiffPane::selectionChanged, this, &DiffViewerWidget::updateNavigationControls);
    connect(m_leftPane, &CodeDiffPane::cursorPositionChanged, this, &DiffViewerWidget::updateNavigationControls);
    connect(m_rightPane, &CodeDiffPane::cursorPositionChanged, this, &DiffViewerWidget::updateNavigationControls);

    connect(m_leftPane, &CodeDiffPane::hunkTransferRequested, this, [this](int hIdx) {
        copyHunk(hIdx, MergeDirection::LeftToRight);
    });
    connect(m_rightPane, &CodeDiffPane::hunkTransferRequested, this, [this](int hIdx) {
        copyHunk(hIdx, MergeDirection::RightToLeft);
    });
    connect(m_leftPane, &CodeDiffPane::selectedLinesTransferRequested,
            this, &DiffViewerWidget::copySelectedLinesLeftToRight);
    connect(m_rightPane, &CodeDiffPane::selectedLinesTransferRequested,
            this, &DiffViewerWidget::copySelectedLinesRightToLeft);

    connect(m_leftPane, &CodeDiffPane::undoRequested, this, &DiffViewerWidget::undoEdit);
    connect(m_rightPane, &CodeDiffPane::undoRequested, this, &DiffViewerWidget::undoEdit);
    connect(m_leftPane, &CodeDiffPane::redoRequested, this, &DiffViewerWidget::redoEdit);
    connect(m_rightPane, &CodeDiffPane::redoRequested, this, &DiffViewerWidget::redoEdit);
    connect(m_leftPane, &CodeDiffPane::saveRequested, this, &DiffViewerWidget::saveAllModified);
    connect(m_rightPane, &CodeDiffPane::saveRequested, this, &DiffViewerWidget::saveAllModified);

    connect(m_leftPane->verticalScrollBar(), &QScrollBar::valueChanged,
            this, &DiffViewerWidget::syncVerticalScroll);
    connect(m_rightPane->verticalScrollBar(), &QScrollBar::valueChanged,
            this, &DiffViewerWidget::syncVerticalScroll);
    connect(m_leftPane->horizontalScrollBar(), &QScrollBar::valueChanged,
            this, &DiffViewerWidget::syncHorizontalScroll);
    connect(m_rightPane->horizontalScrollBar(), &QScrollBar::valueChanged,
            this, &DiffViewerWidget::syncHorizontalScroll);

    updateNavigationControls();
}

DiffOptions DiffViewerWidget::currentDiffOptions() const {
    DiffOptions opts;
    opts.ignoreAllWhitespace = m_ignoreWhitespaceCheck->isChecked();
    opts.ignoreTrailingWhitespace = false;
    opts.computeInlineDiff = true;
    return opts;
}

bool DiffViewerWidget::compareFiles(const QString &leftPath, const QString &rightPath, bool checkUnsaved) {
    if (checkUnsaved && !confirmSaveOrDiscard()) {
        return false;
    }

    m_recompareTimer->stop();
    m_leftPath = leftPath;
    m_rightPath = rightPath;
    m_currentHunkIndex = -1;
    m_undoStack.clear();
    m_redoStack.clear();
    m_leftDirty = false;
    m_rightDirty = false;

    const DiffOptions opts = currentDiffOptions();
    m_result = DiffEngine::compareFiles(leftPath, rightPath, opts);

    m_leftLines.clear();
    m_rightLines.clear();
    m_savedLeftLines.clear();
    m_savedRightLines.clear();
    m_savedLeftExisted = m_result.leftExists;
    m_savedRightExisted = m_result.rightExists;
    m_leftCrLf = false;
    m_rightCrLf = false;
    m_leftTrailingNewline = true;
    m_rightTrailingNewline = true;

    if (!m_result.isBinary && m_result.errorMessage.isEmpty()) {
        auto loadSideRaw = [](const QString &path,
                              bool exists,
                              QStringList &linesOut,
                              bool &crlfOut,
                              bool &trailingOut) {
            if (!exists || path.isEmpty()) {
                linesOut.clear();
                crlfOut = false;
                trailingOut = true;
                return;
            }
            QFile f(path);
            if (f.open(QIODevice::ReadOnly)) {
                const QByteArray raw = f.readAll();
                DiffEngine::detectTextFormat(raw, crlfOut, trailingOut);
                linesOut = DiffEngine::splitLines(DiffEngine::decodeBytes(raw));
            }
        };

        loadSideRaw(leftPath, m_result.leftExists, m_leftLines, m_leftCrLf, m_leftTrailingNewline);
        loadSideRaw(rightPath, m_result.rightExists, m_rightLines, m_rightCrLf, m_rightTrailingNewline);
        m_savedLeftLines = m_leftLines;
        m_savedRightLines = m_rightLines;
    }

    renderResult(true);
    updateDirtyStateAndControls();
    return true;
}

void DiffViewerWidget::reload() {
    if (!hasActiveDiff()) {
        return;
    }
    if (!confirmSaveOrDiscard()) {
        return;
    }
    compareFiles(m_leftPath, m_rightPath, false);
}

void DiffViewerWidget::clearView(const QString &message) {
    m_recompareTimer->stop();
    m_leftPath.clear();
    m_rightPath.clear();
    m_result = FileDiffResult{};
    m_leftLines.clear();
    m_rightLines.clear();
    m_savedLeftLines.clear();
    m_savedRightLines.clear();
    m_undoStack.clear();
    m_redoStack.clear();
    m_leftDirty = false;
    m_rightDirty = false;
    m_currentHunkIndex = -1;
    m_summaryLabel->setText(tr("No selection"));
    m_emptyLabel->setText(message.isEmpty()
                              ? tr("Select a file to view differences.")
                              : message);
    m_stack->setCurrentWidget(m_emptyLabel);
    updateDirtyStateAndControls();
    updateNavigationControls();
}

void DiffViewerWidget::recomputeTextDiff() {
    const bool prevLeftExists = m_result.leftExists || !m_leftLines.isEmpty();
    const bool prevRightExists = m_result.rightExists || !m_rightLines.isEmpty();

    FileDiffResult next = DiffEngine::compareTextLines(m_leftLines, m_rightLines, currentDiffOptions());
    next.leftPath = m_leftPath;
    next.rightPath = m_rightPath;
    next.leftExists = prevLeftExists;
    next.rightExists = prevRightExists;
    next.identical = next.hunks.isEmpty() && prevLeftExists && prevRightExists;
    m_result = std::move(next);
}

void DiffViewerWidget::onPaneTextEdited() {
    if (auto *pane = qobject_cast<CodeDiffPane *>(sender())) {
        m_lastEditedPane = pane;
    }
    // Enable Save/Undo immediately on first keystroke while full Myers realignment waits 350ms
    const QStringList curLeft = m_leftPane->extractRealLines();
    const QStringList curRight = m_rightPane->extractRealLines();
    const bool wasUnsaved = hasUnsavedChanges();
    m_leftDirty = (curLeft != m_savedLeftLines) || (!m_savedLeftExisted && !curLeft.isEmpty());
    m_rightDirty = (curRight != m_savedRightLines) || (!m_savedRightExisted && !curRight.isEmpty());
    updateHeaderLabels();
    m_saveLeftBtn->setEnabled(m_leftDirty);
    m_saveRightBtn->setEnabled(m_rightDirty);
    m_saveAllBtn->setEnabled(hasUnsavedChanges());
    m_undoBtn->setEnabled(true);
    if (wasUnsaved != hasUnsavedChanges()) {
        emit dirtyStateChanged(hasUnsavedChanges());
    }

    m_recompareTimer->start();
}

void DiffViewerWidget::flushPendingTextEdits(bool reRender) {
    m_recompareTimer->stop();
    if (m_result.isBinary || !m_result.errorMessage.isEmpty() || !hasActiveDiff()) {
        return;
    }
    if (m_viewModeCombo->currentIndex() != 0) {
        return;
    }

    const QStringList newLeft = m_leftPane->extractRealLines();
    const QStringList newRight = m_rightPane->extractRealLines();
    if (newLeft == m_leftLines && newRight == m_rightLines) {
        return;
    }

    pushUndoSnapshot();
    m_leftLines = newLeft;
    m_rightLines = newRight;

    CodeDiffPane *activePane = m_lastEditedPane;
    if (!activePane || (activePane != m_leftPane && activePane != m_rightPane)) {
        activePane = m_rightPane->hasFocus() ? m_rightPane : m_leftPane;
    }

    int realLineIdx = 0;
    int col = 0;
    int oldVisRow = 0;
    const int oldScroll = activePane->verticalScrollBar() ? activePane->verticalScrollBar()->value() : 0;
    activePane->captureLogicalCursor(realLineIdx, col, oldVisRow);

    recomputeTextDiff();
    updateDirtyStateAndControls();

    if (reRender) {
        renderResult(false);
        activePane->restoreLogicalCursor(realLineIdx, col, oldVisRow, oldScroll);
    }
}

void DiffViewerWidget::pushUndoSnapshot() {
    if (m_undoStack.size() >= kMaxUndoSnapshots) {
        m_undoStack.removeFirst();
    }
    m_undoStack.push_back({m_leftLines, m_rightLines});
    m_redoStack.clear();
}

void DiffViewerWidget::undoEdit() {
    flushPendingTextEdits(false);
    if (m_undoStack.isEmpty()) {
        return;
    }
    m_redoStack.push_back({m_leftLines, m_rightLines});
    const EditSnapshot snap = m_undoStack.takeLast();
    m_leftLines = snap.leftLines;
    m_rightLines = snap.rightLines;

    const int savedScroll = m_leftPane->verticalScrollBar()->value();
    recomputeTextDiff();
    renderResult(false);
    m_leftPane->verticalScrollBar()->setValue(savedScroll);
    updateDirtyStateAndControls();
}

void DiffViewerWidget::redoEdit() {
    flushPendingTextEdits(false);
    if (m_redoStack.isEmpty()) {
        return;
    }
    m_undoStack.push_back({m_leftLines, m_rightLines});
    const EditSnapshot snap = m_redoStack.takeLast();
    m_leftLines = snap.leftLines;
    m_rightLines = snap.rightLines;

    const int savedScroll = m_leftPane->verticalScrollBar()->value();
    recomputeTextDiff();
    renderResult(false);
    m_leftPane->verticalScrollBar()->setValue(savedScroll);
    updateDirtyStateAndControls();
}

int DiffViewerWidget::resolveActiveOrCursorHunk(CodeDiffPane *preferredPane) const {
    if (m_result.hunks.isEmpty()) {
        return -1;
    }
    if (preferredPane) {
        const int h = preferredPane->hunkAtRow(preferredPane->textCursor().blockNumber());
        if (h >= 0) {
            return h;
        }
    }
    CodeDiffPane *focused = m_rightPane->hasFocus() ? m_rightPane
                                                    : (m_leftPane->hasFocus() ? m_leftPane : nullptr);
    if (focused) {
        const int h = focused->hunkAtRow(focused->textCursor().blockNumber());
        if (h >= 0) {
            return h;
        }
    }
    if (m_currentHunkIndex >= 0 && m_currentHunkIndex < m_result.hunks.size()) {
        return m_currentHunkIndex;
    }
    return 0;
}

bool DiffViewerWidget::resolveSelectedDiffRange(CodeDiffPane *preferredPane,
                                                int &startRowOut,
                                                int &endRowOut) const {
    auto tryPane = [&](CodeDiffPane *pane) -> bool {
        if (!pane) {
            return false;
        }
        int r1 = 0;
        int r2 = 0;
        pane->selectedRowRange(r1, r2);
        if (pane->rangeHasDifferences(r1, r2)) {
            startRowOut = r1;
            endRowOut = r2;
            return true;
        }
        return false;
    };

    if (m_leftPane->textCursor().hasSelection() && tryPane(m_leftPane)) {
        return true;
    }
    if (m_rightPane->textCursor().hasSelection() && tryPane(m_rightPane)) {
        return true;
    }
    if (m_rightPane->hasFocus() && tryPane(m_rightPane)) {
        return true;
    }
    if (m_leftPane->hasFocus() && tryPane(m_leftPane)) {
        return true;
    }
    if (tryPane(preferredPane)) {
        return true;
    }
    CodeDiffPane *other = (preferredPane == m_leftPane) ? m_rightPane : m_leftPane;
    return tryPane(other);
}

void DiffViewerWidget::applyRowRangeTransfer(int startRow, int endRow, MergeDirection direction) {
    flushPendingTextEdits(false);
    if (m_result.isBinary || m_result.rows.isEmpty()) {
        return;
    }

    const QStringList updated = DiffEngine::applyDiffRows(
        m_result, m_leftLines, m_rightLines, startRow, endRow, direction);

    if (direction == MergeDirection::LeftToRight) {
        if (updated == m_rightLines) {
            return;
        }
        pushUndoSnapshot();
        m_rightLines = updated;
    } else {
        if (updated == m_leftLines) {
            return;
        }
        pushUndoSnapshot();
        m_leftLines = updated;
    }

    const int savedScroll = m_leftPane->verticalScrollBar()->value();
    recomputeTextDiff();
    renderResult(false);
    m_leftPane->verticalScrollBar()->setValue(savedScroll);
    updateDirtyStateAndControls();
}

void DiffViewerWidget::copyHunk(int hunkIndex, MergeDirection direction) {
    flushPendingTextEdits(false);
    if (hunkIndex < 0 || hunkIndex >= m_result.hunks.size()) {
        return;
    }
    const DiffHunk h = m_result.hunks[hunkIndex];
    applyRowRangeTransfer(h.startRow, h.startRow + h.rowCount - 1, direction);
}

void DiffViewerWidget::copyActiveHunkLeftToRight() {
    flushPendingTextEdits(false);
    const int hIdx = resolveActiveOrCursorHunk(m_leftPane);
    if (hIdx >= 0) {
        copyHunk(hIdx, MergeDirection::LeftToRight);
    }
}

void DiffViewerWidget::copyActiveHunkRightToLeft() {
    flushPendingTextEdits(false);
    const int hIdx = resolveActiveOrCursorHunk(m_rightPane);
    if (hIdx >= 0) {
        copyHunk(hIdx, MergeDirection::RightToLeft);
    }
}

void DiffViewerWidget::copySelectedLinesLeftToRight() {
    flushPendingTextEdits(false);
    int r1 = 0;
    int r2 = 0;
    if (resolveSelectedDiffRange(m_leftPane, r1, r2)) {
        applyRowRangeTransfer(r1, r2, MergeDirection::LeftToRight);
    }
}

void DiffViewerWidget::copySelectedLinesRightToLeft() {
    flushPendingTextEdits(false);
    int r1 = 0;
    int r2 = 0;
    if (resolveSelectedDiffRange(m_rightPane, r1, r2)) {
        applyRowRangeTransfer(r1, r2, MergeDirection::RightToLeft);
    }
}

bool DiffViewerWidget::saveSide(bool leftSide) {
    flushPendingTextEdits(false);

    QString &path = leftSide ? m_leftPath : m_rightPath;
    const QStringList &lines = leftSide ? m_leftLines : m_rightLines;
    const bool usesCrLf = leftSide ? m_leftCrLf : m_rightCrLf;
    const bool trailingNl = leftSide ? m_leftTrailingNewline : m_rightTrailingNewline;

    if (path.isEmpty()) {
        const QString chosen = QFileDialog::getSaveFileName(
            this,
            leftSide ? tr("Save left file") : tr("Save right file"),
            QDir::homePath());
        if (chosen.isEmpty()) {
            return false;
        }
        path = chosen;
    }

    const QFileInfo fi(path);
    QDir().mkpath(fi.absolutePath());

    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(
            this,
            tr("Save error"),
            tr("Could not open '%1' for writing:\n%2").arg(path, out.errorString()));
        return false;
    }

    const QByteArray encoded = DiffEngine::encodeLines(lines, usesCrLf, trailingNl);
    if (out.write(encoded) != encoded.size() || !out.commit()) {
        QMessageBox::warning(
            this,
            tr("Save error"),
            tr("Failed to save '%1':\n%2").arg(path, out.errorString()));
        return false;
    }

    if (leftSide) {
        m_savedLeftLines = m_leftLines;
        m_savedLeftExisted = true;
        m_result.leftExists = true;
        m_result.leftPath = m_leftPath;
    } else {
        m_savedRightLines = m_rightLines;
        m_savedRightExisted = true;
        m_result.rightExists = true;
        m_result.rightPath = m_rightPath;
    }

    recomputeTextDiff();
    const int savedScroll = m_leftPane->verticalScrollBar()->value();
    renderResult(false);
    m_leftPane->verticalScrollBar()->setValue(savedScroll);
    updateDirtyStateAndControls();
    emit filesSaved(m_leftPath, m_rightPath);
    return true;
}

bool DiffViewerWidget::saveLeft() {
    return m_leftDirty ? saveSide(true) : true;
}

bool DiffViewerWidget::saveRight() {
    return m_rightDirty ? saveSide(false) : true;
}

bool DiffViewerWidget::saveAllModified() {
    flushPendingTextEdits(false);
    if (m_leftDirty && !saveSide(true)) {
        return false;
    }
    if (m_rightDirty && !saveSide(false)) {
        return false;
    }
    return true;
}

bool DiffViewerWidget::confirmSaveOrDiscard() {
    flushPendingTextEdits(false);
    if (!hasUnsavedChanges()) {
        return true;
    }

    QString details;
    if (m_leftDirty && m_rightDirty) {
        details = tr("Both left and right files have unsaved changes.\nSave changes before continuing?");
    } else if (m_leftDirty) {
        details = tr("The left file has unsaved changes:\n%1\n\nSave changes before continuing?")
                      .arg(m_leftPath.isEmpty() ? tr("(untitled)") : m_leftPath);
    } else {
        details = tr("The right file has unsaved changes:\n%1\n\nSave changes before continuing?")
                      .arg(m_rightPath.isEmpty() ? tr("(untitled)") : m_rightPath);
    }

    const auto btn = QMessageBox::question(
        this,
        tr("Unsaved changes"),
        details,
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);

    if (btn == QMessageBox::Save) {
        return saveAllModified();
    }
    if (btn == QMessageBox::Discard) {
        return true;
    }
    return false;
}

void DiffViewerWidget::updateHeaderLabels() {
    auto formatHeader = [](const QString &path, bool exists, bool dirty, bool isLeft) {
        QString label;
        if (path.isEmpty()) {
            label = isLeft ? tr("Left (unsaved)") : tr("Right (unsaved)");
        } else if (!exists && !dirty) {
            label = isLeft ? tr("%1 (does not exist)").arg(path)
                           : tr("%1 (does not exist)").arg(path);
        } else {
            label = path;
        }
        if (dirty) {
            label = QStringLiteral("* ") + label;
        }
        return label;
    };

    m_leftHeaderLabel->setText(formatHeader(m_leftPath, m_savedLeftExisted, m_leftDirty, true));
    m_leftHeaderLabel->setToolTip(m_leftPath);
    m_rightHeaderLabel->setText(formatHeader(m_rightPath, m_savedRightExisted, m_rightDirty, false));
    m_rightHeaderLabel->setToolTip(m_rightPath);
}

void DiffViewerWidget::updateDirtyStateAndControls() {
    const bool wasUnsaved = hasUnsavedChanges();
    m_leftDirty = (m_leftLines != m_savedLeftLines) || (!m_savedLeftExisted && !m_leftLines.isEmpty());
    m_rightDirty = (m_rightLines != m_savedRightLines) || (!m_savedRightExisted && !m_rightLines.isEmpty());

    updateHeaderLabels();
    m_saveLeftBtn->setEnabled(m_leftDirty);
    m_saveRightBtn->setEnabled(m_rightDirty);
    m_saveAllBtn->setEnabled(hasUnsavedChanges());
    m_undoBtn->setEnabled(!m_undoStack.isEmpty());
    m_redoBtn->setEnabled(!m_redoStack.isEmpty());

    const bool editableText = !m_result.isBinary && m_result.errorMessage.isEmpty() &&
                              hasActiveDiff() && (m_viewModeCombo->currentIndex() == 0);
    m_leftPane->setEditableMode(editableText);
    m_rightPane->setEditableMode(editableText);
    m_mergeBar->setVisible(!m_result.isBinary && hasActiveDiff() && m_result.errorMessage.isEmpty());

    if (wasUnsaved != hasUnsavedChanges()) {
        emit dirtyStateChanged(hasUnsavedChanges());
    }
    updateNavigationControls();
}

void DiffViewerWidget::onViewModeChanged(int) {
    flushPendingTextEdits(false);
    if (!m_result.isBinary && m_result.errorMessage.isEmpty() && hasActiveDiff()) {
        renderResult(true);
        updateDirtyStateAndControls();
    }
}

void DiffViewerWidget::onOptionsChanged() {
    flushPendingTextEdits(false);
    if (!m_result.isBinary && m_result.errorMessage.isEmpty() && hasActiveDiff()) {
        recomputeTextDiff();
        renderResult(false);
        updateDirtyStateAndControls();
    }
}

void DiffViewerWidget::syncVerticalScroll(int value) {
    if (m_syncingScroll) {
        return;
    }
    m_syncingScroll = true;
    auto *src = qobject_cast<QScrollBar *>(sender());
    if (src == m_leftPane->verticalScrollBar()) {
        m_rightPane->verticalScrollBar()->setValue(value);
    } else if (src == m_rightPane->verticalScrollBar()) {
        m_leftPane->verticalScrollBar()->setValue(value);
    }
    m_syncingScroll = false;
}

void DiffViewerWidget::syncHorizontalScroll(int value) {
    if (m_syncingScroll) {
        return;
    }
    m_syncingScroll = true;
    auto *src = qobject_cast<QScrollBar *>(sender());
    if (src == m_leftPane->horizontalScrollBar()) {
        m_rightPane->horizontalScrollBar()->setValue(value);
    } else if (src == m_rightPane->horizontalScrollBar()) {
        m_leftPane->horizontalScrollBar()->setValue(value);
    }
    m_syncingScroll = false;
}

void DiffViewerWidget::renderResult(bool resetScroll) {
    if (!m_result.errorMessage.isEmpty()) {
        m_summaryLabel->setText(tr("Error comparing"));
        m_emptyLabel->setText(m_result.errorMessage);
        m_stack->setCurrentWidget(m_emptyLabel);
        m_mergeBar->setVisible(false);
        updateNavigationControls();
        return;
    }

    if (m_result.isBinary) {
        renderBinary();
        m_stack->setCurrentWidget(m_binaryWidget);
        m_mergeBar->setVisible(false);
        updateNavigationControls();
        return;
    }

    if (m_result.leftExists && m_result.rightExists && m_result.identical) {
        m_summaryLabel->setText(tr("Identical files (%1 lines)")
                                    .arg(m_result.stats.equalLines));
    } else if (m_result.leftExists && !m_result.rightExists && m_rightLines.isEmpty()) {
        m_summaryLabel->setText(tr("Left only (%1 lines)")
                                    .arg(m_result.stats.deletedLines));
    } else if (!m_result.leftExists && m_result.rightExists && m_leftLines.isEmpty()) {
        m_summaryLabel->setText(tr("Right only (%1 lines)")
                                    .arg(m_result.stats.addedLines));
    } else {
        m_summaryLabel->setText(
            tr("+%1 added, -%2 deleted, ~%3 modified (%4 hunks)")
                .arg(m_result.stats.addedLines)
                .arg(m_result.stats.deletedLines)
                .arg(m_result.stats.modifiedLines)
                .arg(m_result.hunks.size()));
    }

    if (m_viewModeCombo->currentIndex() == 0) {
        renderSideBySide(resetScroll);
        m_stack->setCurrentWidget(m_sideBySideSplitter);
    } else {
        renderUnified();
        m_stack->setCurrentWidget(m_unifiedPane);
    }

    if (!m_result.hunks.isEmpty()) {
        if (m_currentHunkIndex < 0 || m_currentHunkIndex >= m_result.hunks.size()) {
            m_currentHunkIndex = 0;
        }
        const DiffHunk &hunk = m_result.hunks[m_currentHunkIndex];
        if (m_viewModeCombo->currentIndex() == 0) {
            m_leftPane->setActiveHunkRange(hunk.startRow, hunk.rowCount);
            m_rightPane->setActiveHunkRange(hunk.startRow, hunk.rowCount);
        }
    } else {
        m_currentHunkIndex = -1;
    }

    updateNavigationControls();
}

void DiffViewerWidget::renderSideBySide(bool resetScroll) {
    updateHeaderLabels();

    QString leftText;
    QString rightText;
    QVector<PaneLineInfo> leftInfos;
    QVector<PaneLineInfo> rightInfos;

    leftInfos.reserve(m_result.rows.size());
    rightInfos.reserve(m_result.rows.size());

    QVector<int> rowToHunk(m_result.rows.size(), -1);
    QVector<bool> rowIsHunkStart(m_result.rows.size(), false);
    for (int h = 0; h < m_result.hunks.size(); ++h) {
        const DiffHunk &hk = m_result.hunks[h];
        if (hk.startRow >= 0 && hk.startRow < m_result.rows.size()) {
            rowIsHunkStart[hk.startRow] = true;
        }
        for (int r = hk.startRow; r < hk.startRow + hk.rowCount && r < m_result.rows.size(); ++r) {
            if (r >= 0) {
                rowToHunk[r] = h;
            }
        }
    }

    for (int i = 0; i < m_result.rows.size(); ++i) {
        const AlignedDiffRow &row = m_result.rows[i];
        if (i > 0) {
            leftText.append(QLatin1Char('\n'));
            rightText.append(QLatin1Char('\n'));
        }

        PaneLineInfo li;
        li.op = row.op;
        li.lineNumber = row.leftLineNumber;
        li.isFiller = (row.leftLineNumber < 0);
        li.hunkIndex = rowToHunk[i];
        li.isHunkStart = rowIsHunkStart[i];
        li.inlineSpans = row.leftChangedSpans;
        leftInfos.push_back(li);
        leftText.append(row.leftLineNumber >= 0 ? row.leftText : QString());

        PaneLineInfo ri;
        ri.op = row.op;
        ri.lineNumber = row.rightLineNumber;
        ri.isFiller = (row.rightLineNumber < 0);
        ri.hunkIndex = rowToHunk[i];
        ri.isHunkStart = rowIsHunkStart[i];
        ri.inlineSpans = row.rightChangedSpans;
        rightInfos.push_back(ri);
        rightText.append(row.rightLineNumber >= 0 ? row.rightText : QString());
    }

    const int prevVScroll = m_leftPane->verticalScrollBar()->value();
    const int prevHScroll = m_leftPane->horizontalScrollBar()->value();

    m_syncingScroll = true;
    m_leftPane->setDiffContent(leftText, leftInfos);
    m_rightPane->setDiffContent(rightText, rightInfos);
    m_leftPane->verticalScrollBar()->setValue(resetScroll ? 0 : prevVScroll);
    m_rightPane->verticalScrollBar()->setValue(resetScroll ? 0 : prevVScroll);
    m_leftPane->horizontalScrollBar()->setValue(resetScroll ? 0 : prevHScroll);
    m_rightPane->horizontalScrollBar()->setValue(resetScroll ? 0 : prevHScroll);
    m_syncingScroll = false;
}

void DiffViewerWidget::renderUnified() {
    QString text;
    QVector<PaneLineInfo> infos;

    auto appendLine = [&](const QString &line, DiffOp op, int lineNum) {
        if (!infos.isEmpty()) {
            text.append(QLatin1Char('\n'));
        }
        text.append(line);
        PaneLineInfo info;
        info.op = op;
        info.lineNumber = lineNum;
        infos.push_back(info);
    };

    for (const AlignedDiffRow &row : m_result.rows) {
        switch (row.op) {
        case DiffOp::Equal:
            appendLine(QStringLiteral("  ") + row.leftText, DiffOp::Equal, row.rightLineNumber);
            break;
        case DiffOp::Delete:
            appendLine(QStringLiteral("- ") + row.leftText, DiffOp::Delete, row.leftLineNumber);
            break;
        case DiffOp::Insert:
            appendLine(QStringLiteral("+ ") + row.rightText, DiffOp::Insert, row.rightLineNumber);
            break;
        case DiffOp::Replace:
            appendLine(QStringLiteral("- ") + row.leftText, DiffOp::Delete, row.leftLineNumber);
            appendLine(QStringLiteral("+ ") + row.rightText, DiffOp::Insert, row.rightLineNumber);
            break;
        }
    }

    m_unifiedPane->setDiffContent(text, infos);
}

QString DiffViewerWidget::formatHexDump(const QByteArray &data, qint64 baseOffset) {
    if (data.isEmpty()) {
        return tr("(no data)");
    }
    QString out;
    for (int i = 0; i < data.size(); i += 16) {
        const qint64 addr = baseOffset + i;
        out += QStringLiteral("%1  ").arg(addr, 8, 16, QLatin1Char('0'));
        QString ascii;
        for (int j = 0; j < 16; ++j) {
            if (i + j < data.size()) {
                const unsigned char b = static_cast<unsigned char>(data.at(i + j));
                out += QStringLiteral("%1 ").arg(b, 2, 16, QLatin1Char('0'));
                ascii.append((b >= 32 && b < 127) ? QChar(b) : QLatin1Char('.'));
            } else {
                out += QStringLiteral("   ");
            }
            if (j == 7) {
                out += QLatin1Char(' ');
            }
        }
        out += QStringLiteral(" |%1|\n").arg(ascii);
    }
    return out;
}

void DiffViewerWidget::renderBinary() {
    const BinaryDiffInfo &info = m_result.binaryInfo;
    const QString status = info.identical
                               ? tr("Binary files are identical")
                               : tr("Binary files differ");
    m_summaryLabel->setText(status);

    const QString firstDiff = (info.firstDiffOffset >= 0)
                                  ? tr("0x%1 (%2 bytes)")
                                        .arg(info.firstDiffOffset, 0, 16)
                                        .arg(info.firstDiffOffset)
                                  : tr("None");

    m_binarySummaryLabel->setText(
        tr("<b>%1</b><br/>"
           "<b>Left:</b> %2 (%3) — SHA-256: <code>%4</code><br/>"
           "<b>Right:</b> %5 (%6) — SHA-256: <code>%7</code><br/>"
           "<b>First differing byte:</b> %8")
            .arg(status,
                 m_result.leftExists ? FolderTreeModel::formatFileSize(info.leftSize) : tr("missing"),
                 info.leftModified.isValid() ? info.leftModified.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : QStringLiteral("-"),
                 info.leftSha256.isEmpty() ? QStringLiteral("-") : QString::fromLatin1(info.leftSha256),
                 m_result.rightExists ? FolderTreeModel::formatFileSize(info.rightSize) : tr("missing"),
                 info.rightModified.isValid() ? info.rightModified.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : QStringLiteral("-"),
                 info.rightSha256.isEmpty() ? QStringLiteral("-") : QString::fromLatin1(info.rightSha256),
                 firstDiff));

    const qint64 baseOffset = std::max<qint64>(0, info.firstDiffOffset - 16);
    m_binaryLeftHex->setPlainText(formatHexDump(info.leftSample, baseOffset));
    m_binaryRightHex->setPlainText(formatHexDump(info.rightSample, baseOffset));
}

void DiffViewerWidget::updateNavigationControls() {
    const int total = m_result.hunks.size();
    const bool sideBySide = !m_result.isBinary && m_result.errorMessage.isEmpty() &&
                            hasActiveDiff() && (m_viewModeCombo->currentIndex() == 0);
    const bool hasHunks = sideBySide && total > 0;

    m_prevDiffBtn->setEnabled(hasHunks);
    m_nextDiffBtn->setEnabled(hasHunks);
    m_copyHunkToRightBtn->setEnabled(hasHunks);
    m_copyHunkToLeftBtn->setEnabled(hasHunks);

    int selR1 = 0;
    int selR2 = 0;
    const bool hasSelDiff = sideBySide && resolveSelectedDiffRange(m_leftPane, selR1, selR2);
    m_copyLinesToRightBtn->setEnabled(hasSelDiff);
    m_copyLinesToLeftBtn->setEnabled(hasSelDiff);

    if (total == 0) {
        m_hunkCounterLabel->setText(QStringLiteral("0 / 0"));
    } else {
        const int shown = (m_currentHunkIndex >= 0 && m_currentHunkIndex < total)
                              ? (m_currentHunkIndex + 1)
                              : 1;
        m_hunkCounterLabel->setText(QStringLiteral("%1 / %2").arg(shown).arg(total));
    }
}

void DiffViewerWidget::navigateNextDiff() {
    flushPendingTextEdits(true);
    if (m_result.hunks.isEmpty() || m_viewModeCombo->currentIndex() != 0) {
        return;
    }
    m_currentHunkIndex = (m_currentHunkIndex + 1) % m_result.hunks.size();
    const DiffHunk &hunk = m_result.hunks[m_currentHunkIndex];
    m_leftPane->setActiveHunkRange(hunk.startRow, hunk.rowCount);
    m_rightPane->setActiveHunkRange(hunk.startRow, hunk.rowCount);
    m_leftPane->scrollToRow(hunk.startRow);
    updateNavigationControls();
}

void DiffViewerWidget::navigatePreviousDiff() {
    flushPendingTextEdits(true);
    if (m_result.hunks.isEmpty() || m_viewModeCombo->currentIndex() != 0) {
        return;
    }
    m_currentHunkIndex = (m_currentHunkIndex - 1 + m_result.hunks.size()) % m_result.hunks.size();
    const DiffHunk &hunk = m_result.hunks[m_currentHunkIndex];
    m_leftPane->setActiveHunkRange(hunk.startRow, hunk.rowCount);
    m_rightPane->setActiveHunkRange(hunk.startRow, hunk.rowCount);
    m_leftPane->scrollToRow(hunk.startRow);
    updateNavigationControls();
}

} // namespace comparito
