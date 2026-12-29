#pragma once

#include "core/DiffTypes.h"

#include <QVector>
#include <QWidget>

namespace comparito {

class DiffOverviewBar : public QWidget {
    Q_OBJECT

public:
    explicit DiffOverviewBar(QWidget *parent = nullptr);

    QSize sizeHint() const override;

    void setDiffRows(const QVector<AlignedDiffRow> &rows,
                     int activeHunkStart = -1,
                     int activeHunkCount = 0);

    void setViewportRange(int firstVisibleRow, int visibleRowCount, int totalRows);

signals:
    void rowJumpRequested(int targetRow);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    void jumpFromY(int y);

    QVector<DiffOp> m_rowOps;
    int m_activeStart = -1;
    int m_activeCount = 0;
    int m_firstVisible = 0;
    int m_visibleCount = 0;
    int m_totalRows = 0;
};

} // namespace comparito
