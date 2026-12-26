#include "ui/CodeDiffPane.h"

#include <QApplication>
#include <QFontDatabase>
#include <QPainter>
#include <QPalette>
#include <QTextBlock>

namespace comparito {

class CodeDiffPane::LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(CodeDiffPane *pane)
        : QWidget(pane), m_pane(pane) {}

    QSize sizeHint() const override {
        return QSize(m_pane->lineNumberAreaWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        m_pane->lineNumberAreaPaintEvent(event);
    }

private:
    CodeDiffPane *m_pane;
};

CodeDiffPane::CodeDiffPane(Side side, QWidget *parent)
    : QPlainTextEdit(parent),
      m_side(side),
      m_lineNumberArea(new LineNumberArea(this)) {
    setReadOnly(true);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setCenterOnScroll(false);

    connect(this, &CodeDiffPane::blockCountChanged,
            this, &CodeDiffPane::updateLineNumberAreaWidth);
    connect(this, &CodeDiffPane::updateRequest,
            this, &CodeDiffPane::updateLineNumberArea);

    updateLineNumberAreaWidth(0);
}

int CodeDiffPane::lineNumberAreaWidth() const {
    int maxLine = 1;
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
    return 12 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void CodeDiffPane::updateLineNumberAreaWidth(int) {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeDiffPane::updateLineNumberArea(const QRect &rect, int dy) {
    if (dy != 0) {
        m_lineNumberArea->scroll(0, dy);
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
}

void CodeDiffPane::setDiffContent(const QString &plainText,
                                  const QVector<PaneLineInfo> &lineInfos) {
    m_lineInfos = lineInfos;
    m_activeHunkStart = -1;
    m_activeHunkCount = 0;

    setPlainText(plainText);
    updateLineNumberAreaWidth(blockCount());
    applyHighlights();
    viewport()->update();
    m_lineNumberArea->update();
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

    setExtraSelections(selections);
}

void CodeDiffPane::paintEvent(QPaintEvent *event) {
    QPlainTextEdit::paintEvent(event);

    if (m_activeHunkStart < 0 || m_activeHunkCount <= 0) {
        return;
    }

    QPainter painter(viewport());
    const QColor markerColor = QApplication::palette().color(QPalette::Highlight);
    painter.fillRect(0, 0, 0, 0, Qt::transparent);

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
    const QPalette pal = QApplication::palette();
    painter.fillRect(event->rect(), pal.color(QPalette::Window));

    const QColor borderColor = pal.color(QPalette::Mid);
    painter.setPen(borderColor);
    painter.drawLine(m_lineNumberArea->width() - 1, event->rect().top(),
                     m_lineNumberArea->width() - 1, event->rect().bottom());

    const QColor textColor = pal.color(QPalette::Disabled, QPalette::WindowText);
    const QColor activeColor = pal.color(QPalette::Highlight);

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top() && blockNumber < m_lineInfos.size()) {
            const PaneLineInfo &info = m_lineInfos[blockNumber];
            const QColor bg = lineBackgroundColor(info);
            if (bg.isValid()) {
                painter.fillRect(0, top, m_lineNumberArea->width() - 1, bottom - top, bg);
            }
            if (info.isActiveHunk) {
                painter.fillRect(0, top, 3, bottom - top, activeColor);
            }
            if (info.lineNumber > 0) {
                painter.setPen(info.isActiveHunk ? pal.color(QPalette::WindowText) : textColor);
                const QString num = QString::number(info.lineNumber);
                painter.drawText(0, top, m_lineNumberArea->width() - 6, fontMetrics().height(),
                                 Qt::AlignRight | Qt::AlignVCenter, num);
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

} // namespace comparito
