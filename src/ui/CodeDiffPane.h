#pragma once

#include "core/DiffTypes.h"

#include <QPlainTextEdit>
#include <QVector>
#include <QWidget>

namespace comparito {

struct PaneLineInfo {
    int lineNumber = -1; // -1 para hueco de alineacion
    DiffOp op = DiffOp::Equal;
    bool isFiller = false;
    bool isActiveHunk = false;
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

    void setDiffContent(const QString &plainText, const QVector<PaneLineInfo> &lineInfos);
    void setActiveHunkRange(int startRow, int rowCount);
    void scrollToRow(int row);
    int lineNumberAreaWidth() const;

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect &rect, int dy);

private:
    class LineNumberArea;

    void lineNumberAreaPaintEvent(QPaintEvent *event);
    void applyHighlights();
    QColor lineBackgroundColor(const PaneLineInfo &info) const;
    QColor inlineHighlightColor(DiffOp op) const;

    Side m_side;
    QWidget *m_lineNumberArea = nullptr;
    QVector<PaneLineInfo> m_lineInfos;
    int m_activeHunkStart = -1;
    int m_activeHunkCount = 0;
};

} // namespace comparito
