#include "ui/CodeDiffPane.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextBlockUserData>
#include <QToolTip>
#include <QUrl>

#include <algorithm>

namespace comparito {

namespace {

class DiffBlockData : public QTextBlockUserData {
public:
    explicit DiffBlockData(bool filler) : isFiller(filler) {}
    bool isFiller = false;
};

constexpr int kActionLanePx = 20;

} // namespace

class CodeDiffPane::LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(CodeDiffPane *pane)
        : QWidget(pane), m_pane(pane) {
        setMouseTracking(true);
    }

    QSize sizeHint() const override {
        return QSize(m_pane->lineNumberAreaWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        m_pane->lineNumberAreaPaintEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        m_pane->handleGutterMouseMove(event->pos());
        QWidget::mouseMoveEvent(event);
    }

    void leaveEvent(QEvent *event) override {
        m_pane->handleGutterMouseLeave();
        QWidget::leaveEvent(event);
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            m_pane->handleGutterClick(event->pos());
        }
        QWidget::mousePressEvent(event);
    }

    bool event(QEvent *event) override {
        if (event->type() == QEvent::ToolTip) {
            auto *helpEvent = static_cast<QHelpEvent *>(event);
            const QString tip = m_pane->gutterToolTipAt(helpEvent->pos());
            if (!tip.isEmpty()) {
                QToolTip::showText(helpEvent->globalPos(), tip, this);
            } else {
                QToolTip::hideText();
                event->ignore();
            }
            return true;
        }
        return QWidget::event(event);
    }

private:
    CodeDiffPane *m_pane;
};

CodeDiffPane::CodeDiffPane(Side side, QWidget *parent)
    : QPlainTextEdit(parent),
      m_side(side),
      m_lineNumberArea(new LineNumberArea(this)),
      m_highlighter(new SyntaxHighlighter(document())) {
    setReadOnly(side == Side::Unified);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setCenterOnScroll(false);
    setAcceptDrops(true);

    connect(this, &CodeDiffPane::blockCountChanged,
            this, &CodeDiffPane::updateLineNumberAreaWidth);
    connect(this, &CodeDiffPane::updateRequest,
            this, &CodeDiffPane::updateLineNumberArea);
    connect(document(), &QTextDocument::contentsChanged, this, [this]() {
        if (!m_updatingProgrammatically && !isReadOnly()) {
            emit userTextEdited();
        }
    });

    updateLineNumberAreaWidth(0);
}

void CodeDiffPane::setEditableMode(bool editable) {
    setReadOnly(!editable || m_side == Side::Unified);
    updateLineNumberAreaWidth(blockCount());
    m_lineNumberArea->update();
}

void CodeDiffPane::setSyntaxLanguage(SyntaxLanguage language) {
    if (m_highlighter) {
        m_highlighter->setLanguage(language);
    }
}

int CodeDiffPane::actionLaneWidth() const {
    return (!isReadOnly() && m_side != Side::Unified) ? kActionLanePx : 0;
}

int CodeDiffPane::lineNumberAreaWidth() const {
    int maxLine = std::max(1, blockCount());
    for (const auto &info : m_lineInfos) {
        if (info.lineNumber > maxLine) {
            maxLine = info.lineNumber;
        }
    }
    int digits = 1;
    while (maxLine >= 10) {
        maxLine /= 10;
        ++digits;
    }
    digits = std::max(digits, 3);
    return 12 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits + actionLaneWidth();
}

void CodeDiffPane::updateLineNumberAreaWidth(int) {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeDiffPane::updateLineNumberArea(const QRect &rect, int dy) {
    if (dy != 0) {
        m_lineNumberArea->scroll(0, dy);
        emit viewportMetricsChanged();
    } else {
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());
    }
    if (rect.contains(viewport()->rect())) {
        updateLineNumberAreaWidth(0);
    }
}

void CodeDiffPane::resizeEvent(QResizeEvent *event) {
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    m_lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
    emit viewportMetricsChanged();
}

int CodeDiffPane::firstVisibleRow() const {
    return firstVisibleBlock().blockNumber();
}

int CodeDiffPane::visibleRowCount() const {
    const int fh = std::max(1, fontMetrics().lineSpacing());
    return std::max(1, viewport()->height() / fh);
}

void CodeDiffPane::setDiffContent(const QString &plainText,
                                  const QVector<PaneLineInfo> &lineInfos) {
    m_updatingProgrammatically = true;
    m_lineInfos = lineInfos;
    m_activeHunkStart = -1;
    m_activeHunkCount = 0;
    m_hoveredHunkIndex = -1;

    setPlainText(plainText);

    QTextBlock block = document()->firstBlock();
    int row = 0;
    while (block.isValid()) {
        const bool filler = (row < m_lineInfos.size()) ? m_lineInfos[row].isFiller : false;
        block.setUserData(new DiffBlockData(filler));
        block = block.next();
        ++row;
    }

    updateLineNumberAreaWidth(blockCount());
    applyHighlights();
    viewport()->update();
    m_lineNumberArea->update();
    m_updatingProgrammatically = false;
    emit viewportMetricsChanged();
}

int CodeDiffPane::setSearchQuery(const QString &query, bool caseSensitive, bool useRegex) {
    m_searchMatches.clear();
    m_activeSearchMatch = -1;

    if (query.isEmpty()) {
        applyHighlights();
        return 0;
    }

    const QString fullText = document()->toPlainText();
    if (useRegex) {
        QRegularExpression::PatternOptions opts = QRegularExpression::MultilineOption;
        if (!caseSensitive) {
            opts |= QRegularExpression::CaseInsensitiveOption;
        }
        const QRegularExpression rx(query, opts);
        if (rx.isValid()) {
            auto it = rx.globalMatch(fullText);
            while (it.hasNext()) {
                const auto m = it.next();
                if (m.capturedLength() > 0) {
                    m_searchMatches.push_back({static_cast<int>(m.capturedStart()),
                                               static_cast<int>(m.capturedLength())});
                }
            }
        }
    } else {
        const Qt::CaseSensitivity cs = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
        int pos = 0;
        while ((pos = fullText.indexOf(query, pos, cs)) >= 0) {
            m_searchMatches.push_back({pos, query.size()});
            pos += std::max(1, static_cast<int>(query.size()));
        }
    }

    applyHighlights();
    return m_searchMatches.size();
}

void CodeDiffPane::setActiveSearchMatch(int matchIndex, bool scrollAndFocus) {
    if (matchIndex < 0 || matchIndex >= m_searchMatches.size()) {
        m_activeSearchMatch = -1;
        applyHighlights();
        return;
    }

    m_activeSearchMatch = matchIndex;
    const SearchMatch &m = m_searchMatches[matchIndex];
    if (scrollAndFocus) {
        QTextCursor c(document());
        c.setPosition(m.startPos);
        c.setPosition(m.startPos + m.length, QTextCursor::KeepAnchor);
        m_updatingProgrammatically = true;
        setTextCursor(c);
        centerCursor();
        m_updatingProgrammatically = false;
    }
    applyHighlights();
}

void CodeDiffPane::clearSearchMatches() {
    if (m_searchMatches.isEmpty() && m_activeSearchMatch < 0) {
        return;
    }
    m_searchMatches.clear();
    m_activeSearchMatch = -1;
    applyHighlights();
}

bool CodeDiffPane::scrollToRealLine(int realLineNumber) {
    if (realLineNumber <= 0) {
        return false;
    }
    int bestRow = -1;
    for (int i = 0; i < m_lineInfos.size(); ++i) {
        const int ln = m_lineInfos[i].lineNumber;
        if (ln == realLineNumber) {
            bestRow = i;
            break;
        }
        if (ln > 0 && ln <= realLineNumber) {
            bestRow = i;
        }
    }
    if (bestRow < 0 && blockCount() > 0) {
        bestRow = std::clamp(realLineNumber - 1, 0, blockCount() - 1);
    }
    if (bestRow >= 0) {
        scrollToRow(bestRow);
        return true;
    }
    return false;
}

QStringList CodeDiffPane::extractRealLines() const {
    QStringList lines;
    QTextBlock block = document()->firstBlock();
    if (document()->blockCount() == 1 && block.text().isEmpty()) {
        const auto *data = static_cast<const DiffBlockData *>(block.userData());
        if (data && data->isFiller) {
            return {};
        }
        if (m_lineInfos.isEmpty()) {
            return {};
        }
    }

    while (block.isValid()) {
        const auto *data = static_cast<const DiffBlockData *>(block.userData());
        if (data && data->isFiller && block.text().isEmpty()) {
            block = block.next();
            continue;
        }
        lines.append(block.text());
        block = block.next();
    }
    return lines;
}

void CodeDiffPane::captureLogicalCursor(int &realLineIndexOut,
                                        int &columnOut,
                                        int &visualRowOut) const {
    const QTextCursor c = textCursor();
    const QTextBlock target = c.block();
    visualRowOut = target.blockNumber();
    columnOut = c.positionInBlock();

    int realIdx = 0;
    QTextBlock block = document()->firstBlock();
    while (block.isValid() && block != target) {
        const auto *data = static_cast<const DiffBlockData *>(block.userData());
        if (!(data && data->isFiller && block.text().isEmpty())) {
            ++realIdx;
        }
        block = block.next();
    }
    realLineIndexOut = realIdx;
}

void CodeDiffPane::restoreLogicalCursor(int realLineIndex,
                                        int column,
                                        int oldVisualRow,
                                        int oldScrollValue) {
    QTextBlock chosen = document()->firstBlock();
    int seenReal = 0;
    QTextBlock block = document()->firstBlock();
    while (block.isValid()) {
        const auto *data = static_cast<const DiffBlockData *>(block.userData());
        const bool skipped = (data && data->isFiller && block.text().isEmpty());
        if (!skipped) {
            chosen = block;
            if (seenReal == realLineIndex) {
                break;
            }
            ++seenReal;
        }
        block = block.next();
    }

    if (!chosen.isValid()) {
        chosen = document()->lastBlock();
    }

    const int newVisualRow = chosen.blockNumber();
    const int maxCol = std::max(0, chosen.length() - 1);
    QTextCursor cursor(chosen);
    cursor.setPosition(chosen.position() + std::clamp(column, 0, maxCol));

    m_updatingProgrammatically = true;
    setTextCursor(cursor);
    if (verticalScrollBar()) {
        const int adjusted = std::max(0, oldScrollValue + (newVisualRow - oldVisualRow));
        verticalScrollBar()->setValue(adjusted);
    }
    m_updatingProgrammatically = false;
}

void CodeDiffPane::selectedRowRange(int &startRowOut, int &endRowOut) const {
    const QTextCursor c = textCursor();
    if (!c.hasSelection()) {
        startRowOut = c.blockNumber();
        endRowOut = startRowOut;
        return;
    }
    const QTextBlock bStart = document()->findBlock(c.selectionStart());
    const QTextBlock bEnd = document()->findBlock(c.selectionEnd());
    startRowOut = bStart.isValid() ? bStart.blockNumber() : 0;
    endRowOut = bEnd.isValid() ? bEnd.blockNumber() : startRowOut;
    if (endRowOut > startRowOut && c.selectionEnd() == bEnd.position()) {
        --endRowOut;
    }
}

bool CodeDiffPane::rangeHasDifferences(int startRow, int endRow) const {
    const int r1 = std::max(0, std::min(startRow, endRow));
    const int r2 = std::min(static_cast<int>(m_lineInfos.size()) - 1, std::max(startRow, endRow));
    for (int r = r1; r <= r2; ++r) {
        if (m_lineInfos[r].op != DiffOp::Equal) {
            return true;
        }
    }
    return false;
}

int CodeDiffPane::hunkAtRow(int row) const {
    if (row < 0 || row >= m_lineInfos.size()) {
        return -1;
    }
    return m_lineInfos[row].hunkIndex;
}

void CodeDiffPane::setActiveHunkRange(int startRow, int rowCount) {
    m_activeHunkStart = startRow;
    m_activeHunkCount = rowCount;
    for (int i = 0; i < m_lineInfos.size(); ++i) {
        m_lineInfos[i].isActiveHunk = (startRow >= 0 && i >= startRow && i < startRow + rowCount);
    }
    applyHighlights();
    viewport()->update();
    m_lineNumberArea->update();
}

void CodeDiffPane::scrollToRow(int row) {
    if (row < 0) {
        return;
    }
    QTextBlock block = document()->findBlockByNumber(row);
    if (!block.isValid()) {
        return;
    }
    QTextCursor cursor(block);
    setTextCursor(cursor);
    centerCursor();
}

void CodeDiffPane::keyPressEvent(QKeyEvent *event) {
    if (event->matches(QKeySequence::Save)) {
        emit saveRequested();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Find)) {
        emit findRequested();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::FindNext)) {
        emit findNextRequested();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::FindPrevious)) {
        emit findPrevRequested();
        event->accept();
        return;
    }
    if ((event->modifiers() & Qt::ControlModifier) && event->key() == Qt::Key_G) {
        emit goToLineRequested();
        event->accept();
        return;
    }

    if (!isReadOnly()) {
        if (event->matches(QKeySequence::Undo)) {
            emit undoRequested();
            event->accept();
            return;
        }
        if (event->matches(QKeySequence::Redo)) {
            emit redoRequested();
            event->accept();
            return;
        }

        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter ||
            (!event->text().isEmpty() && event->text().at(0).isPrint())) {
            QTextBlock cur = textCursor().block();
            if (auto *data = static_cast<DiffBlockData *>(cur.userData())) {
                if (data->isFiller) {
                    data->isFiller = false;
                }
            }
        }
    }

    QPlainTextEdit::keyPressEvent(event);
}

void CodeDiffPane::dragEnterEvent(QDragEnterEvent *event) {
    if (event->mimeData()->hasUrls()) {
        for (const QUrl &u : event->mimeData()->urls()) {
            if (u.isLocalFile() && QFileInfo(u.toLocalFile()).isFile()) {
                event->acceptProposedAction();
                return;
            }
        }
    }
    QPlainTextEdit::dragEnterEvent(event);
}

void CodeDiffPane::dragMoveEvent(QDragMoveEvent *event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        return;
    }
    QPlainTextEdit::dragMoveEvent(event);
}

void CodeDiffPane::dropEvent(QDropEvent *event) {
    if (event->mimeData()->hasUrls()) {
        for (const QUrl &u : event->mimeData()->urls()) {
            if (u.isLocalFile() && QFileInfo(u.toLocalFile()).isFile()) {
                emit fileDroppedOnPane(u.toLocalFile());
                event->acceptProposedAction();
                return;
            }
        }
    }
    QPlainTextEdit::dropEvent(event);
}

void CodeDiffPane::contextMenuEvent(QContextMenuEvent *event) {
    QMenu *menu = createStandardContextMenu();

    if (!isReadOnly() && m_side != Side::Unified) {
        if (!textCursor().hasSelection()) {
            setTextCursor(cursorForPosition(event->pos()));
        }

        int rStart = 0;
        int rEnd = 0;
        selectedRowRange(rStart, rEnd);
        const bool hasDiffInSelection = rangeHasDifferences(rStart, rEnd);
        const int hunkIdx = hunkAtRow(textCursor().blockNumber());

        if (hasDiffInSelection || hunkIdx >= 0) {
            menu->addSeparator();
        }

        if (hasDiffInSelection) {
            const QString label = (m_side == Side::Left)
                                      ? tr("Copy selected differing line(s) to Right →")
                                      : tr("← Copy selected differing line(s) to Left");
            QAction *linesAct = menu->addAction(label);
            linesAct->setShortcut(QKeySequence(m_side == Side::Left
                                                   ? QStringLiteral("Alt+Shift+Right")
                                                   : QStringLiteral("Alt+Shift+Left")));
            connect(linesAct, &QAction::triggered, this, &CodeDiffPane::selectedLinesTransferRequested);
        }

        if (hunkIdx >= 0) {
            const QString label = (m_side == Side::Left)
                                      ? tr("Copy difference block to Right →")
                                      : tr("← Copy difference block to Left");
            QAction *hunkAct = menu->addAction(label);
            hunkAct->setShortcut(QKeySequence(m_side == Side::Left
                                                  ? QStringLiteral("Alt+Right")
                                                  : QStringLiteral("Alt+Left")));
            connect(hunkAct, &QAction::triggered, this, [this, hunkIdx]() {
                emit hunkTransferRequested(hunkIdx);
            });
        }
    }

    menu->addSeparator();
    QAction *findAct = menu->addAction(tr("Find in file..."));
    findAct->setShortcut(QKeySequence::Find);
    connect(findAct, &QAction::triggered, this, &CodeDiffPane::findRequested);

    QAction *gotoAct = menu->addAction(tr("Go to line..."));
    gotoAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+G")));
    connect(gotoAct, &QAction::triggered, this, &CodeDiffPane::goToLineRequested);

    menu->exec(event->globalPos());
    delete menu;
}

int CodeDiffPane::rowAtGutterY(int y) const {
    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid()) {
        if (block.isVisible() && y >= top && y < bottom) {
            return blockNumber;
        }
        if (top > y) {
            break;
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
    return -1;
}

bool CodeDiffPane::isInActionLane(const QPoint &pos, int *hunkIndexOut) const {
    const int laneW = actionLaneWidth();
    if (laneW <= 0 || pos.x() < m_lineNumberArea->width() - laneW) {
        return false;
    }
    const int row = rowAtGutterY(pos.y());
    const int hIdx = hunkAtRow(row);
    if (hIdx < 0) {
        return false;
    }
    if (hunkIndexOut) {
        *hunkIndexOut = hIdx;
    }
    return true;
}

void CodeDiffPane::handleGutterMouseMove(const QPoint &pos) {
    int hIdx = -1;
    if (isInActionLane(pos, &hIdx)) {
        m_lineNumberArea->setCursor(Qt::PointingHandCursor);
    } else {
        m_lineNumberArea->unsetCursor();
        hIdx = -1;
    }
    if (hIdx != m_hoveredHunkIndex) {
        m_hoveredHunkIndex = hIdx;
        m_lineNumberArea->update();
    }
}

void CodeDiffPane::handleGutterMouseLeave() {
    if (m_hoveredHunkIndex != -1) {
        m_hoveredHunkIndex = -1;
        m_lineNumberArea->unsetCursor();
        m_lineNumberArea->update();
    }
}

void CodeDiffPane::handleGutterClick(const QPoint &pos) {
    int hIdx = -1;
    if (isInActionLane(pos, &hIdx) && hIdx >= 0) {
        emit hunkTransferRequested(hIdx);
    }
}

QString CodeDiffPane::gutterToolTipAt(const QPoint &pos) const {
    int hIdx = -1;
    if (!isInActionLane(pos, &hIdx) || hIdx < 0) {
        return {};
    }
    return (m_side == Side::Left)
               ? tr("Copy this difference block to Right (Alt+Right)")
               : tr("Copy this difference block to Left (Alt+Left)");
}

QColor CodeDiffPane::lineBackgroundColor(const PaneLineInfo &info) const {
    const bool isDark = QApplication::palette().color(QPalette::Base).lightness() < 128;

    if (info.isFiller) {
        return isDark ? QColor(52, 56, 62, 180) : QColor(232, 234, 238, 220);
    }

    switch (info.op) {
    case DiffOp::Equal:
        return {};
    case DiffOp::Insert:
        return isDark ? QColor(30, 84, 46, 140) : QColor(214, 245, 214);
    case DiffOp::Delete:
        return isDark ? QColor(102, 34, 38, 140) : QColor(255, 218, 218);
    case DiffOp::Replace:
        if (m_side == Side::Left) {
            return isDark ? QColor(92, 66, 22, 145) : QColor(255, 238, 190);
        }
        if (m_side == Side::Right) {
            return isDark ? QColor(28, 72, 102, 145) : QColor(212, 234, 255);
        }
        return isDark ? QColor(92, 66, 22, 145) : QColor(255, 238, 190);
    }
    return {};
}

QColor CodeDiffPane::inlineHighlightColor(DiffOp op) const {
    const bool isDark = QApplication::palette().color(QPalette::Base).lightness() < 128;

    if (op == DiffOp::Insert) {
        return isDark ? QColor(46, 138, 72, 210) : QColor(152, 226, 152);
    }
    if (op == DiffOp::Delete) {
        return isDark ? QColor(168, 52, 58, 210) : QColor(246, 154, 154);
    }
    if (m_side == Side::Left) {
        return isDark ? QColor(164, 114, 30, 215) : QColor(255, 206, 104);
    }
    return isDark ? QColor(42, 118, 174, 215) : QColor(148, 204, 255);
}

void CodeDiffPane::applyHighlights() {
    QList<QTextEdit::ExtraSelection> selections;
    const bool isDark = QApplication::palette().color(QPalette::Base).lightness() < 128;

    QTextBlock block = document()->firstBlock();
    int row = 0;
    while (block.isValid() && row < m_lineInfos.size()) {
        const PaneLineInfo &info = m_lineInfos[row];
        const QColor bg = lineBackgroundColor(info);

        if (bg.isValid()) {
            QTextEdit::ExtraSelection sel;
            sel.format.setBackground(bg);
            sel.format.setProperty(QTextFormat::FullWidthSelection, true);
            sel.cursor = QTextCursor(block);
            sel.cursor.clearSelection();
            selections.append(sel);
        }

        if (!info.inlineSpans.isEmpty()) {
            const QColor spanColor = inlineHighlightColor(info.op);
            const int blockPos = block.position();
            const int blockLen = std::max(0, block.length() - 1);

            for (const InlineSpan &span : info.inlineSpans) {
                if (span.start < 0 || span.length <= 0 || span.start >= blockLen) {
                    continue;
                }
                const int endOffset = std::min(span.start + span.length, blockLen);
                QTextEdit::ExtraSelection sel;
                sel.format.setBackground(spanColor);
                QTextCursor cursor(document());
                cursor.setPosition(blockPos + span.start);
                cursor.setPosition(blockPos + endOffset, QTextCursor::KeepAnchor);
                sel.cursor = cursor;
                selections.append(sel);
            }
        }

        block = block.next();
        ++row;
    }

    if (!m_searchMatches.isEmpty()) {
        const int docLen = std::max(0, document()->characterCount() - 1);
        const QColor matchBg = isDark ? QColor(180, 140, 20, 210) : QColor(255, 235, 80, 230);
        const QColor activeMatchBg = isDark ? QColor(235, 110, 25, 245) : QColor(255, 152, 32, 245);

        for (int i = 0; i < m_searchMatches.size(); ++i) {
            const SearchMatch &m = m_searchMatches[i];
            if (m.startPos < 0 || m.length <= 0 || m.startPos >= docLen) {
                continue;
            }
            const int endPos = std::min(docLen, m.startPos + m.length);
            QTextEdit::ExtraSelection sel;
            sel.format.setBackground(i == m_activeSearchMatch ? activeMatchBg : matchBg);
            QTextCursor c(document());
            c.setPosition(m.startPos);
            c.setPosition(endPos, QTextCursor::KeepAnchor);
            sel.cursor = c;
            selections.append(sel);
        }
    }

    setExtraSelections(selections);
}

void CodeDiffPane::paintEvent(QPaintEvent *event) {
    QPlainTextEdit::paintEvent(event);

    if (m_activeHunkStart < 0 || m_activeHunkCount <= 0) {
        return;
    }

    QPainter painter(viewport());
    const QColor markerColor = QApplication::palette().color(QPalette::Highlight);

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
    qreal bottom = top + blockBoundingRect(block).height();

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            if (blockNumber >= m_activeHunkStart &&
                blockNumber < m_activeHunkStart + m_activeHunkCount) {
                painter.fillRect(0, static_cast<int>(top), 3, static_cast<int>(bottom - top), markerColor);
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + blockBoundingRect(block).height();
        ++blockNumber;
    }
}

void CodeDiffPane::lineNumberAreaPaintEvent(QPaintEvent *event) {
    QPainter painter(m_lineNumberArea);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QPalette pal = QApplication::palette();
    painter.fillRect(event->rect(), pal.color(QPalette::Window));

    const int totalW = m_lineNumberArea->width();
    const int laneW = actionLaneWidth();
    const int numRightEdge = totalW - laneW - 5;

    const QColor borderColor = pal.color(QPalette::Mid);
    painter.setPen(borderColor);
    painter.drawLine(totalW - 1, event->rect().top(), totalW - 1, event->rect().bottom());

    const QColor textColor = pal.color(QPalette::Disabled, QPalette::WindowText);
    const QColor activeColor = pal.color(QPalette::Highlight);
    const QColor accentText = pal.color(QPalette::HighlightedText);

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        const int rowH = bottom - top;
        if (block.isVisible() && bottom >= event->rect().top() && blockNumber < m_lineInfos.size()) {
            const PaneLineInfo &info = m_lineInfos[blockNumber];
            const QColor bg = lineBackgroundColor(info);
            if (bg.isValid()) {
                painter.fillRect(0, top, totalW - 1, rowH, bg);
            }
            if (info.isActiveHunk) {
                painter.fillRect(0, top, 3, rowH, activeColor);
            }
            if (info.lineNumber > 0) {
                painter.setPen(info.isActiveHunk ? pal.color(QPalette::WindowText) : textColor);
                const QString num = QString::number(info.lineNumber);
                painter.drawText(0, top, numRightEdge, rowH,
                                 Qt::AlignRight | Qt::AlignVCenter, num);
            }

            if (laneW > 0 && info.hunkIndex >= 0 &&
                (info.isHunkStart || info.hunkIndex == m_hoveredHunkIndex)) {
                const bool hovered = (info.hunkIndex == m_hoveredHunkIndex);
                const QRect badgeRect(totalW - laneW + 1, top + 1, laneW - 3, std::max(12, rowH - 2));
                if (hovered && info.isHunkStart) {
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(activeColor);
                    painter.drawRoundedRect(badgeRect, 3.0, 3.0);
                } else if (hovered) {
                    QColor subtle = activeColor;
                    subtle.setAlpha(70);
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(subtle);
                    painter.drawRoundedRect(badgeRect, 3.0, 3.0);
                }

                if (info.isHunkStart) {
                    painter.setPen(hovered ? accentText : activeColor);
                    QFont arrowFont = font();
                    arrowFont.setBold(true);
                    painter.setFont(arrowFont);
                    const QString arrow = (m_side == Side::Left)
                                              ? QStringLiteral("→")
                                              : QStringLiteral("←");
                    painter.drawText(badgeRect, Qt::AlignCenter, arrow);
                    painter.setFont(font());
                }
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

} // namespace comparito
