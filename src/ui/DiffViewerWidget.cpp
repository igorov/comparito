#include "ui/DiffViewerWidget.h"

#include "core/DiffEngine.h"
#include "models/FolderTreeModel.h"
#include "ui/CodeDiffPane.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace comparito {

DiffViewerWidget::DiffViewerWidget(QWidget *parent)
    : QWidget(parent) {
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(4);

    // Barra superior de controles del diff
    auto *toolbarLayout = new QHBoxLayout();
    toolbarLayout->setContentsMargins(6, 4, 6, 2);

    m_summaryLabel = new QLabel(QStringLiteral("Selecciona un archivo para ver sus diferencias."), this);
    m_summaryLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_summaryLabel->setMinimumWidth(0);
    QFont summaryFont = m_summaryLabel->font();
    summaryFont.setBold(true);
    m_summaryLabel->setFont(summaryFont);

    m_viewModeCombo = new QComboBox(this);
    m_viewModeCombo->addItem(QStringLiteral("Lado a lado"));
    m_viewModeCombo->addItem(QStringLiteral("Unificada"));

    m_ignoreWhitespaceCheck = new QCheckBox(QStringLiteral("Ignorar espacios"), this);

    m_prevDiffBtn = new QToolButton(this);
    m_prevDiffBtn->setIcon(QIcon::fromTheme(QStringLiteral("go-up")));
    m_prevDiffBtn->setText(QStringLiteral("Anterior"));
    m_prevDiffBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_prevDiffBtn->setToolTip(QStringLiteral("Diferencia anterior (Shift+F7)"));

    m_hunkCounterLabel = new QLabel(QStringLiteral("0 / 0"), this);
    m_hunkCounterLabel->setMinimumWidth(52);
    m_hunkCounterLabel->setAlignment(Qt::AlignCenter);

    m_nextDiffBtn = new QToolButton(this);
    m_nextDiffBtn->setIcon(QIcon::fromTheme(QStringLiteral("go-down")));
    m_nextDiffBtn->setText(QStringLiteral("Siguiente"));
    m_nextDiffBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_nextDiffBtn->setToolTip(QStringLiteral("Siguiente diferencia (F7)"));

    toolbarLayout->addWidget(m_summaryLabel, 1);
    toolbarLayout->addWidget(m_ignoreWhitespaceCheck);
    toolbarLayout->addWidget(m_viewModeCombo);
    toolbarLayout->addSpacing(8);
    toolbarLayout->addWidget(m_prevDiffBtn);
    toolbarLayout->addWidget(m_hunkCounterLabel);
    toolbarLayout->addWidget(m_nextDiffBtn);
    mainLayout->addLayout(toolbarLayout);

    // Pila de vistas: vacio, lado a lado, unificada, binario
    m_stack = new QStackedWidget(this);

    // Pagina 0: mensaje vacio / informativo
    m_emptyLabel = new QLabel(QStringLiteral("Sin archivo seleccionado."), this);
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setWordWrap(true);
    m_stack->addWidget(m_emptyLabel);

    // Pagina 1: lado a lado
    m_sideBySideSplitter = new QSplitter(Qt::Horizontal, this);

    auto *leftContainer = new QWidget(this);
    leftContainer->setMinimumWidth(0);
    auto *leftLayout = new QVBoxLayout(leftContainer);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(2);
    m_leftHeaderLabel = new QLabel(QStringLiteral("Izquierda"), this);
    m_leftHeaderLabel->setContentsMargins(6, 2, 6, 2);
    m_leftHeaderLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_leftHeaderLabel->setMinimumWidth(0);
    m_leftHeaderLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_leftPane = new CodeDiffPane(CodeDiffPane::Side::Left, this);
    leftLayout->addWidget(m_leftHeaderLabel);
    leftLayout->addWidget(m_leftPane, 1);

    auto *rightContainer = new QWidget(this);
    rightContainer->setMinimumWidth(0);
    auto *rightLayout = new QVBoxLayout(rightContainer);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(2);
    m_rightHeaderLabel = new QLabel(QStringLiteral("Derecha"), this);
    m_rightHeaderLabel->setContentsMargins(6, 2, 6, 2);
    m_rightHeaderLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_rightHeaderLabel->setMinimumWidth(0);
    m_rightHeaderLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_rightPane = new CodeDiffPane(CodeDiffPane::Side::Right, this);
    rightLayout->addWidget(m_rightHeaderLabel);
    rightLayout->addWidget(m_rightPane, 1);

    m_sideBySideSplitter->addWidget(leftContainer);
    m_sideBySideSplitter->addWidget(rightContainer);
    m_sideBySideSplitter->setStretchFactor(0, 1);
    m_sideBySideSplitter->setStretchFactor(1, 1);
    m_sideBySideSplitter->setSizes({1, 1});
    m_stack->addWidget(m_sideBySideSplitter);

    // Pagina 2: vista unificada
    m_unifiedPane = new CodeDiffPane(CodeDiffPane::Side::Unified, this);
    m_stack->addWidget(m_unifiedPane);

    // Pagina 3: comparacion binaria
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
    binLeftLayout->addWidget(new QLabel(QStringLiteral("Hexadecimal Izquierda:"), binLeftBox));
    m_binaryLeftHex = new QPlainTextEdit(binLeftBox);
    m_binaryLeftHex->setReadOnly(true);
    m_binaryLeftHex->setFont(fixedFont);
    binLeftLayout->addWidget(m_binaryLeftHex, 1);

    auto *binRightBox = new QWidget(hexSplitter);
    auto *binRightLayout = new QVBoxLayout(binRightBox);
    binRightLayout->setContentsMargins(0, 0, 0, 0);
    binRightLayout->addWidget(new QLabel(QStringLiteral("Hexadecimal Derecha:"), binRightBox));
    m_binaryRightHex = new QPlainTextEdit(binRightBox);
    m_binaryRightHex->setReadOnly(true);
    m_binaryRightHex->setFont(fixedFont);
    binRightLayout->addWidget(m_binaryRightHex, 1);

    hexSplitter->addWidget(binLeftBox);
    hexSplitter->addWidget(binRightBox);
    binLayout->addWidget(hexSplitter, 1);
    m_stack->addWidget(m_binaryWidget);

    mainLayout->addWidget(m_stack, 1);

    // Conexiones
    connect(m_viewModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &DiffViewerWidget::onViewModeChanged);
    connect(m_ignoreWhitespaceCheck, &QCheckBox::toggled,
            this, &DiffViewerWidget::onOptionsChanged);
    connect(m_prevDiffBtn, &QToolButton::clicked,
            this, &DiffViewerWidget::navigatePreviousDiff);
    connect(m_nextDiffBtn, &QToolButton::clicked,
            this, &DiffViewerWidget::navigateNextDiff);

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

void DiffViewerWidget::compareFiles(const QString &leftPath, const QString &rightPath) {
    m_leftPath = leftPath;
    m_rightPath = rightPath;
    m_currentHunkIndex = -1;

    DiffOptions opts;
    opts.ignoreAllWhitespace = m_ignoreWhitespaceCheck->isChecked();
    opts.ignoreTrailingWhitespace = false;
    opts.computeInlineDiff = true;

    m_result = DiffEngine::compareFiles(leftPath, rightPath, opts);
    renderResult();
}

void DiffViewerWidget::reload() {
    if (hasActiveDiff()) {
        compareFiles(m_leftPath, m_rightPath);
    }
}

void DiffViewerWidget::clearView(const QString &message) {
    m_leftPath.clear();
    m_rightPath.clear();
    m_result = FileDiffResult{};
    m_currentHunkIndex = -1;
    m_summaryLabel->setText(QStringLiteral("Sin selección"));
    m_emptyLabel->setText(message.isEmpty()
                              ? QStringLiteral("Selecciona un archivo para ver sus diferencias.")
                              : message);
    m_stack->setCurrentWidget(m_emptyLabel);
    updateNavigationControls();
}

void DiffViewerWidget::onViewModeChanged(int) {
    if (!m_result.isBinary && m_result.errorMessage.isEmpty() &&
        (m_result.leftExists || m_result.rightExists)) {
        renderResult();
    }
}

void DiffViewerWidget::onOptionsChanged() {
    reload();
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

void DiffViewerWidget::renderResult() {
    if (!m_result.errorMessage.isEmpty()) {
        m_summaryLabel->setText(QStringLiteral("Error al comparar"));
        m_emptyLabel->setText(m_result.errorMessage);
        m_stack->setCurrentWidget(m_emptyLabel);
        updateNavigationControls();
        return;
    }

    if (m_result.isBinary) {
        renderBinary();
        m_stack->setCurrentWidget(m_binaryWidget);
        updateNavigationControls();
        return;
    }

    if (m_result.leftExists && m_result.rightExists && m_result.identical) {
        m_summaryLabel->setText(QStringLiteral("Archivos idénticos (%1 líneas)")
                                    .arg(m_result.stats.equalLines));
    } else if (m_result.leftExists && !m_result.rightExists) {
        m_summaryLabel->setText(QStringLiteral("Solo en izquierda (%1 líneas)")
                                    .arg(m_result.stats.deletedLines));
    } else if (!m_result.leftExists && m_result.rightExists) {
        m_summaryLabel->setText(QStringLiteral("Solo en derecha (%1 líneas)")
                                    .arg(m_result.stats.addedLines));
    } else {
        m_summaryLabel->setText(
            QStringLiteral("+%1 añadidas, -%2 eliminadas, ~%3 modificadas  (%4 bloques)")
                .arg(m_result.stats.addedLines)
                .arg(m_result.stats.deletedLines)
                .arg(m_result.stats.modifiedLines)
                .arg(m_result.hunks.size()));
    }

    if (m_viewModeCombo->currentIndex() == 0) {
        renderSideBySide();
        m_stack->setCurrentWidget(m_sideBySideSplitter);
    } else {
        renderUnified();
        m_stack->setCurrentWidget(m_unifiedPane);
    }

    if (!m_result.hunks.isEmpty()) {
        m_currentHunkIndex = 0;
        const DiffHunk &hunk = m_result.hunks.first();
        if (m_viewModeCombo->currentIndex() == 0) {
            m_leftPane->setActiveHunkRange(hunk.startRow, hunk.rowCount);
            m_rightPane->setActiveHunkRange(hunk.startRow, hunk.rowCount);
        }
    } else {
        m_currentHunkIndex = -1;
    }

    updateNavigationControls();
}

void DiffViewerWidget::renderSideBySide() {
    m_leftHeaderLabel->setText(m_leftPath.isEmpty() ? QStringLiteral("Izquierda (no existe)") : m_leftPath);
    m_leftHeaderLabel->setToolTip(m_leftPath);
    m_rightHeaderLabel->setText(m_rightPath.isEmpty() ? QStringLiteral("Derecha (no existe)") : m_rightPath);
    m_rightHeaderLabel->setToolTip(m_rightPath);

    QString leftText;
    QString rightText;
    QVector<PaneLineInfo> leftInfos;
    QVector<PaneLineInfo> rightInfos;

    leftInfos.reserve(m_result.rows.size());
    rightInfos.reserve(m_result.rows.size());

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
        li.inlineSpans = row.leftChangedSpans;
        leftInfos.push_back(li);
        leftText.append(row.leftLineNumber >= 0 ? row.leftText : QString());

        PaneLineInfo ri;
        ri.op = row.op;
        ri.lineNumber = row.rightLineNumber;
        ri.isFiller = (row.rightLineNumber < 0);
        ri.inlineSpans = row.rightChangedSpans;
        rightInfos.push_back(ri);
        rightText.append(row.rightLineNumber >= 0 ? row.rightText : QString());
    }

    m_syncingScroll = true;
    m_leftPane->setDiffContent(leftText, leftInfos);
    m_rightPane->setDiffContent(rightText, rightInfos);
    m_leftPane->verticalScrollBar()->setValue(0);
    m_rightPane->verticalScrollBar()->setValue(0);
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
        return QStringLiteral("(sin datos)");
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
                               ? QStringLiteral("Archivos binarios idénticos")
                               : QStringLiteral("Archivos binarios diferentes");
    m_summaryLabel->setText(status);

    const QString firstDiff = (info.firstDiffOffset >= 0)
                                  ? QStringLiteral("0x%1 (%2 bytes)")
                                        .arg(info.firstDiffOffset, 0, 16)
                                        .arg(info.firstDiffOffset)
                                  : QStringLiteral("Ninguno");

    m_binarySummaryLabel->setText(
        QStringLiteral("<b>%1</b><br/>"
                       "<b>Izquierda:</b> %2 (%3) — SHA-256: <code>%4</code><br/>"
                       "<b>Derecha:</b> %5 (%6) — SHA-256: <code>%7</code><br/>"
                       "<b>Primer byte distinto:</b> %8")
            .arg(status,
                 m_result.leftExists ? FolderTreeModel::formatFileSize(info.leftSize) : QStringLiteral("no existe"),
                 info.leftModified.isValid() ? info.leftModified.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : QStringLiteral("-"),
                 info.leftSha256.isEmpty() ? QStringLiteral("-") : QString::fromLatin1(info.leftSha256),
                 m_result.rightExists ? FolderTreeModel::formatFileSize(info.rightSize) : QStringLiteral("no existe"),
                 info.rightModified.isValid() ? info.rightModified.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) : QStringLiteral("-"),
                 info.rightSha256.isEmpty() ? QStringLiteral("-") : QString::fromLatin1(info.rightSha256),
                 firstDiff));

    const qint64 baseOffset = std::max<qint64>(0, info.firstDiffOffset - 16);
    m_binaryLeftHex->setPlainText(formatHexDump(info.leftSample, baseOffset));
    m_binaryRightHex->setPlainText(formatHexDump(info.rightSample, baseOffset));
}

void DiffViewerWidget::updateNavigationControls() {
    const int total = m_result.hunks.size();
    const bool enabled = !m_result.isBinary && total > 0 && m_viewModeCombo->currentIndex() == 0;
    m_prevDiffBtn->setEnabled(enabled);
    m_nextDiffBtn->setEnabled(enabled);
    if (total == 0) {
        m_hunkCounterLabel->setText(QStringLiteral("0 / 0"));
    } else {
        m_hunkCounterLabel->setText(QStringLiteral("%1 / %2").arg(m_currentHunkIndex + 1).arg(total));
    }
}

void DiffViewerWidget::navigateNextDiff() {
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
