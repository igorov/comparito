#pragma once

#include "core/DiffTypes.h"

#include <QPlainTextEdit>
#include <QStringList>
#include <QVector>
#include <QWidget>

namespace comparito {

struct PaneLineInfo {
    int lineNumber = -1; // -1 for alignment filler row
    DiffOp op = DiffOp::Equal;
    bool isFiller = false;
    bool isActiveHunk = false;
    bool isHunkStart = false;
    int hunkIndex = -1;
    QVector<InlineSpan> inlineSpans;
};

class CodeDiffPane : public QPlainTextEdit {
    Q_OBJECT

public:
    enum class Side {
        Left,
        Right,
        Unified
    };

    explicit CodeDiffPane(Side side, QWidget *parent = nullptr);

    Side side() const { return m_side; }
    void setEditableMode(bool editable);

    void setDiffContent(const QString &plainText, const QVector<PaneLineInfo> &lineInfos);
    void setActiveHunkRange(int startRow, int rowCount);
    void scrollToRow(int row);
    int lineNumberAreaWidth() const;

    QStringList extractRealLines() const;
    void captureLogicalCursor(int &realLineIndexOut, int &columnOut, int &visualRowOut) const;
    void restoreLogicalCursor(int realLineIndex, int column, int oldVisualRow, int oldScrollValue);
    void selectedRowRange(int &startRowOut, int &endRowOut) const;
    bool rangeHasDifferences(int startRow, int endRow) const;
    int hunkAtRow(int row) const;

signals:
    void userTextEdited();
    void hunkTransferRequested(int hunkIndex);
    void selectedLinesTransferRequested();
    void undoRequested();
    void redoRequested();
    void saveRequested();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect &rect, int dy);

private:
    class LineNumberArea;

    int actionLaneWidth() const;
    int rowAtGutterY(int y) const;
    bool isInActionLane(const QPoint &pos, int *hunkIndexOut = nullptr) const;
    void handleGutterMouseMove(const QPoint &pos);
    void handleGutterMouseLeave();
    void handleGutterClick(const QPoint &pos);
    QString gutterToolTipAt(const QPoint &pos) const;

    void lineNumberAreaPaintEvent(QPaintEvent *event);
    void applyHighlights();
    QColor lineBackgroundColor(const PaneLineInfo &info) const;
    QColor inlineHighlightColor(DiffOp op) const;

    Side m_side;
    QWidget *m_lineNumberArea = nullptr;
    QVector<PaneLineInfo> m_lineInfos;
    int m_activeHunkStart = -1;
    int m_activeHunkCount = 0;
    int m_hoveredHunkIndex = -1;
    bool m_updatingProgrammatically = false;
};

} // namespace comparito
