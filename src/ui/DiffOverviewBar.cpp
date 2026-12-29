#include "ui/DiffOverviewBar.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>

#include <algorithm>

namespace comparito {

DiffOverviewBar::DiffOverviewBar(QWidget *parent)
    : QWidget(parent) {
    setFixedWidth(16);
    setCursor(Qt::PointingHandCursor);
    setToolTip(tr("Difference overview map — click or drag to jump"));
}

QSize DiffOverviewBar::sizeHint() const {
    return QSize(16, 120);
}

void DiffOverviewBar::setDiffRows(const QVector<AlignedDiffRow> &rows,
                                  int activeHunkStart,
                                  int activeHunkCount) {
    m_rowOps.resize(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        m_rowOps[i] = rows[i].op;
    }
    m_activeStart = activeHunkStart;
    m_activeCount = activeHunkCount;
    if (m_totalRows <= 0) {
        m_totalRows = rows.size();
    }
    update();
}

void DiffOverviewBar::setViewportRange(int firstVisibleRow, int visibleRowCount, int totalRows) {
    m_firstVisible = std::max(0, firstVisibleRow);
    m_visibleCount = std::max(1, visibleRowCount);
    m_totalRows = std::max(1, totalRows);
    update();
}

void DiffOverviewBar::jumpFromY(int y) {
    const int total = std::max<int>(m_totalRows, m_rowOps.size());
    if (total <= 0 || height() <= 0) {
        return;
    }
    const double ratio = std::clamp(static_cast<double>(y) / static_cast<double>(height()), 0.0, 1.0);
    const int targetRow = std::clamp(static_cast<int>(ratio * total) - m_visibleCount / 3,
                                     0, std::max(0, total - 1));
    emit rowJumpRequested(targetRow);
}

void DiffOverviewBar::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        jumpFromY(event->pos().y());
    }
    QWidget::mousePressEvent(event);
}

void DiffOverviewBar::mouseMoveEvent(QMouseEvent *event) {
    if (event->buttons() & Qt::LeftButton) {
        jumpFromY(event->pos().y());
    }
    QWidget::mouseMoveEvent(event);
}

void DiffOverviewBar::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    const QPalette pal = QApplication::palette();
    const bool isDark = pal.color(QPalette::Base).lightness() < 128;

    painter.fillRect(rect(), pal.color(QPalette::Window));
    painter.setPen(pal.color(QPalette::Mid));
    painter.drawRect(0, 0, width() - 1, height() - 1);

    const int n = m_rowOps.size();
    if (n <= 0 || height() <= 4) {
        return;
    }

    const QColor addColor = isDark ? QColor(58, 188, 92) : QColor(34, 160, 68);
    const QColor delColor = isDark ? QColor(228, 78, 84) : QColor(210, 48, 54);
    const QColor modColor = isDark ? QColor(238, 174, 56) : QColor(212, 138, 16);

    const int availH = height() - 2;
    int r = 0;
    while (r < n) {
        const DiffOp op = m_rowOps[r];
        if (op == DiffOp::Equal) {
            ++r;
            continue;
        }
        const int runStart = r;
        while (r < n && m_rowOps[r] == op) {
            ++r;
        }
        const int y1 = 1 + (runStart * availH) / n;
        const int y2 = 1 + (r * availH) / n;
        const int barH = std::max(2, y2 - y1);

        QColor c = modColor;
        if (op == DiffOp::Insert) {
            c = addColor;
        } else if (op == DiffOp::Delete) {
            c = delColor;
        }
        painter.fillRect(2, y1, width() - 4, barH, c);
    }

    if (m_activeStart >= 0 && m_activeCount > 0) {
        const int ay1 = 1 + (m_activeStart * availH) / n;
        const int ay2 = 1 + ((m_activeStart + m_activeCount) * availH) / n;
        painter.setPen(pal.color(QPalette::Highlight));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(1, ay1, width() - 3, std::max(3, ay2 - ay1));
    }

    const int total = std::max<int>(m_totalRows, n);
    if (total > 0 && m_visibleCount < total) {
        const int vy = 1 + (m_firstVisible * availH) / total;
        const int vh = std::clamp((m_visibleCount * availH) / total, 10, availH);
        QColor thumb = pal.color(QPalette::Highlight);
        thumb.setAlpha(isDark ? 65 : 55);
        painter.fillRect(1, std::min(vy, height() - 1 - vh), width() - 2, vh, thumb);
        QColor thumbBorder = pal.color(QPalette::Highlight);
        thumbBorder.setAlpha(150);
        painter.setPen(thumbBorder);
        painter.drawRect(1, std::min(vy, height() - 2 - vh), width() - 3, vh);
    }
}

} // namespace comparito
