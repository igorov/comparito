#include "ui/ThreeWayMergeWidget.h"

#include "core/DiffEngine.h"
#include "ui/CodeDiffPane.h"
#include "ui/PathHistoryCombo.h"
#include "ui/SyntaxHighlighter.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace comparito {

namespace {

QWidget *wrapWithHeader(const QString &title, QWidget *content, QWidget *parent) {
    auto *box = new QWidget(parent);
    box->setMinimumWidth(0);
    auto *l = new QVBoxLayout(box);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(2);
    auto *hdr = new QLabel(title, box);
    QFont f = hdr->font();
    f.setBold(true);
    hdr->setFont(f);
    hdr->setContentsMargins(6, 2, 6, 2);
    l->addWidget(hdr);
    l->addWidget(content, 1);
    return box;
}

bool readLinesFromFile(const QString &path, QStringList &linesOut, bool *crlfOut, bool *trailingOut) {
    linesOut.clear();
    if (path.isEmpty()) {
        return true;
    }
    QFile f(path);
    if (!f.exists()) {
        return true; // missing side (e.g. file added on one branch) == empty
    }
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray raw = f.readAll();
    if (crlfOut && trailingOut) {
        DiffEngine::detectTextFormat(raw, *crlfOut, *trailingOut);
    }
    linesOut = DiffEngine::splitLines(DiffEngine::decodeBytes(raw));
    return true;
}

} // namespace

ThreeWayMergeWidget::ThreeWayMergeWidget(QWidget *parent)
    : QWidget(parent) {
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(6);

    // Path selectors
    auto *grid = new QGridLayout();
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(4);

    m_localEdit = new PathHistoryCombo(QStringLiteral("history/mergeLocal"), PathHistoryCombo::PathKind::Files, this);
    m_localEdit->setPlaceholderText(tr("Local / ours (your version)..."));
    m_baseEdit = new PathHistoryCombo(QStringLiteral("history/mergeBase"), PathHistoryCombo::PathKind::Files, this);
    m_baseEdit->setPlaceholderText(tr("Base / common ancestor..."));
    m_remoteEdit = new PathHistoryCombo(QStringLiteral("history/mergeRemote"), PathHistoryCombo::PathKind::Files, this);
    m_remoteEdit->setPlaceholderText(tr("Remote / theirs (incoming version)..."));
    m_outputEdit = new PathHistoryCombo(QStringLiteral("history/mergeOutput"), PathHistoryCombo::PathKind::Files, this);
    m_outputEdit->setPlaceholderText(tr("Output file for the merged result..."));

    auto makeBrowse = [this](PathHistoryCombo *target, bool save) {
        auto *btn = new QToolButton(this);
        btn->setIcon(QIcon::fromTheme(save ? QStringLiteral("document-save-as") : QStringLiteral("document-open")));
        btn->setToolTip(save ? tr("Choose output file") : tr("Choose file"));
        connect(btn, &QToolButton::clicked, this, [this, target, save]() {
            const QString start = target->text().isEmpty() ? QDir::homePath() : target->text();
            const QString p = save ? QFileDialog::getSaveFileName(this, tr("Merged output file"), start)
                                   : QFileDialog::getOpenFileName(this, tr("Select file"), start);
            if (!p.isEmpty()) {
                target->setText(p);
            }
        });
        return btn;
    };

    grid->addWidget(new QLabel(tr("Local:"), this), 0, 0);
    grid->addWidget(m_localEdit, 0, 1);
    grid->addWidget(makeBrowse(m_localEdit, false), 0, 2);
    grid->addWidget(new QLabel(tr("Base:"), this), 0, 3);
    grid->addWidget(m_baseEdit, 0, 4);
    grid->addWidget(makeBrowse(m_baseEdit, false), 0, 5);
    grid->addWidget(new QLabel(tr("Remote:"), this), 1, 0);
    grid->addWidget(m_remoteEdit, 1, 1);
    grid->addWidget(makeBrowse(m_remoteEdit, false), 1, 2);
    grid->addWidget(new QLabel(tr("Output:"), this), 1, 3);
    grid->addWidget(m_outputEdit, 1, 4);
    grid->addWidget(makeBrowse(m_outputEdit, true), 1, 5);

    m_loadBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")), tr("Merge"), this);
    m_loadBtn->setDefault(true);
    grid->addWidget(m_loadBtn, 0, 6, 2, 1);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(4, 1);
    mainLayout->addLayout(grid);

    // Conflict toolbar
    auto *bar = new QHBoxLayout();
    m_statusLabel = new QLabel(tr("Choose Local, Base and Remote files, then press Merge."), this);
    m_statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    QFont sf = m_statusLabel->font();
    sf.setBold(true);
    m_statusLabel->setFont(sf);

    auto makeBtn = [this](const QString &text, const QString &icon, const QString &tip) {
        auto *b = new QToolButton(this);
        if (!icon.isEmpty()) {
            b->setIcon(QIcon::fromTheme(icon));
        }
        b->setText(text);
        b->setToolTip(tip);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setEnabled(false);
        return b;
    };

    m_showBaseCheck = new QCheckBox(tr("Show Base"), this);
    m_showBaseCheck->setChecked(true);
    m_prevConflictBtn = makeBtn(tr("Previous"), QStringLiteral("go-up"), tr("Previous conflict (Shift+F8)"));
    m_nextConflictBtn = makeBtn(tr("Next"), QStringLiteral("go-down"), tr("Next conflict (F8)"));
    m_useLocalBtn = makeBtn(tr("Use Local"), QString(), tr("Resolve current conflict with the Local version (Alt+1)"));
    m_useRemoteBtn = makeBtn(tr("Use Remote"), QString(), tr("Resolve current conflict with the Remote version (Alt+3)"));
    m_useBothLRBtn = makeBtn(tr("Both (Local, Remote)"), QString(), tr("Keep both: Local lines first, then Remote"));
    m_useBothRLBtn = makeBtn(tr("Both (Remote, Local)"), QString(), tr("Keep both: Remote lines first, then Local"));
    m_useBaseBtn = makeBtn(tr("Use Base"), QString(), tr("Revert current conflict to the common ancestor (Alt+2)"));
    m_saveBtn = makeBtn(tr("Save Merged"), QStringLiteral("document-save"), tr("Save merged output (Ctrl+S)"));

    m_useLocalBtn->setShortcut(QKeySequence(QStringLiteral("Alt+1")));
    m_useBaseBtn->setShortcut(QKeySequence(QStringLiteral("Alt+2")));
    m_useRemoteBtn->setShortcut(QKeySequence(QStringLiteral("Alt+3")));
    m_nextConflictBtn->setShortcut(QKeySequence(Qt::Key_F8));
    m_prevConflictBtn->setShortcut(QKeySequence(QStringLiteral("Shift+F8")));

    bar->addWidget(m_statusLabel, 1);
    bar->addWidget(m_showBaseCheck);
    bar->addWidget(m_prevConflictBtn);
    bar->addWidget(m_nextConflictBtn);
    bar->addSpacing(6);
    bar->addWidget(m_useLocalBtn);
    bar->addWidget(m_useBaseBtn);
    bar->addWidget(m_useRemoteBtn);
    bar->addWidget(m_useBothLRBtn);
    bar->addWidget(m_useBothRLBtn);
    bar->addSpacing(6);
    bar->addWidget(m_saveBtn);
    mainLayout->addLayout(bar);

    // Panes
    m_vSplitter = new QSplitter(Qt::Vertical, this);
    m_sourcesSplitter = new QSplitter(Qt::Horizontal, m_vSplitter);

    m_localPane = new CodeDiffPane(CodeDiffPane::Side::Unified, this);
    m_basePane = new CodeDiffPane(CodeDiffPane::Side::Unified, this);
    m_remotePane = new CodeDiffPane(CodeDiffPane::Side::Unified, this);

    m_sourcesSplitter->addWidget(wrapWithHeader(tr("Local (ours)"), m_localPane, m_sourcesSplitter));
    m_baseContainer = wrapWithHeader(tr("Base (common ancestor)"), m_basePane, m_sourcesSplitter);
    m_sourcesSplitter->addWidget(m_baseContainer);
    m_sourcesSplitter->addWidget(wrapWithHeader(tr("Remote (theirs)"), m_remotePane, m_sourcesSplitter));
    m_sourcesSplitter->setSizes({1, 1, 1});

    m_outputPane = new QPlainTextEdit(this);
    m_outputPane->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_outputPane->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_outputPane->setPlaceholderText(tr("Merged result appears here. You can edit it freely before saving."));
    m_outputHighlighter = new SyntaxHighlighter(m_outputPane->document());

    m_vSplitter->addWidget(m_sourcesSplitter);
    m_vSplitter->addWidget(wrapWithHeader(tr("Merged output (editable)"), m_outputPane, m_vSplitter));
    m_vSplitter->setSizes({360, 300});
    mainLayout->addWidget(m_vSplitter, 1);

    connect(m_loadBtn, &QPushButton::clicked, this, &ThreeWayMergeWidget::onLoadClicked);
    connect(m_showBaseCheck, &QCheckBox::toggled, m_baseContainer, &QWidget::setVisible);
    connect(m_prevConflictBtn, &QToolButton::clicked, this, &ThreeWayMergeWidget::previousConflict);
    connect(m_nextConflictBtn, &QToolButton::clicked, this, &ThreeWayMergeWidget::nextConflict);
    connect(m_useLocalBtn, &QToolButton::clicked, this, [this]() { resolveCurrent(ConflictResolution::TakeLocal); });
    connect(m_useRemoteBtn, &QToolButton::clicked, this, [this]() { resolveCurrent(ConflictResolution::TakeRemote); });
    connect(m_useBaseBtn, &QToolButton::clicked, this, [this]() { resolveCurrent(ConflictResolution::TakeBase); });
    connect(m_useBothLRBtn, &QToolButton::clicked, this, [this]() { resolveCurrent(ConflictResolution::TakeLocalThenRemote); });
    connect(m_useBothRLBtn, &QToolButton::clicked, this, [this]() { resolveCurrent(ConflictResolution::TakeRemoteThenLocal); });
    connect(m_saveBtn, &QToolButton::clicked, this, &ThreeWayMergeWidget::saveMerged);
    connect(m_outputPane, &QPlainTextEdit::textChanged, this, &ThreeWayMergeWidget::onOutputEdited);

    for (CodeDiffPane *p : {m_localPane, m_basePane, m_remotePane}) {
        connect(p->verticalScrollBar(), &QScrollBar::valueChanged, this, &ThreeWayMergeWidget::syncVerticalScroll);
    }
}

QString ThreeWayMergeWidget::outputPath() const {
    return m_outputEdit->text().trimmed();
}

QString ThreeWayMergeWidget::mergedText() const {
    return m_outputPane->toPlainText();
}

void ThreeWayMergeWidget::onLoadClicked() {
    if (!confirmSaveOrDiscard()) {
        return;
    }
    loadFiles(m_localEdit->text().trimmed(), m_baseEdit->text().trimmed(),
              m_remoteEdit->text().trimmed(), m_outputEdit->text().trimmed());
}

bool ThreeWayMergeWidget::loadFiles(const QString &localPath,
                                    const QString &basePath,
                                    const QString &remotePath,
                                    const QString &outputPath) {
    m_localEdit->setText(localPath);
    m_baseEdit->setText(basePath);
    m_remoteEdit->setText(remotePath);
    m_outputEdit->setText(outputPath.isEmpty() ? localPath : outputPath);

    if (localPath.isEmpty() || remotePath.isEmpty()) {
        m_statusLabel->setText(tr("Local and Remote files are required (Base may be empty for two-way merge)."));
        return false;
    }

    QStringList baseLines;
    QStringList localLines;
    QStringList remoteLines;
    m_crlf = false;
    m_trailingNewline = true;
    if (!readLinesFromFile(localPath, localLines, &m_crlf, &m_trailingNewline) ||
        !readLinesFromFile(basePath, baseLines, nullptr, nullptr) ||
        !readLinesFromFile(remotePath, remoteLines, nullptr, nullptr)) {
        QMessageBox::warning(this, tr("Merge error"), tr("Could not read one of the input files."));
        return false;
    }

    m_localPath = localPath;
    m_basePath = basePath;
    m_remotePath = remotePath;
    m_localEdit->addToHistory(localPath);
    if (!basePath.isEmpty()) {
        m_baseEdit->addToHistory(basePath);
    }
    m_remoteEdit->addToHistory(remotePath);

    const QString sample = localLines.mid(0, 8).join(QLatin1Char('\n'));
    const SyntaxLanguage lang = SyntaxHighlighter::detectLanguage(localPath, sample);
    for (CodeDiffPane *p : {m_localPane, m_basePane, m_remotePane}) {
        p->setSyntaxLanguage(lang);
    }
    m_outputHighlighter->setLanguage(lang);

    m_merge = ThreeWayMergeEngine::mergeLines(baseLines, localLines, remoteLines);
    m_currentConflict = m_merge.totalConflicts > 0 ? 0 : -1;
    m_outputManuallyEdited = false;

    renderSources();
    regenerateOutput();
    setDirty(true);
    if (m_currentConflict >= 0) {
        focusConflict(0);
    }
    emit titleChanged(tr("Merge: %1").arg(QFileInfo(localPath).fileName()));
    return true;
}

void ThreeWayMergeWidget::renderSources() {
    QString localText;
    QString baseText;
    QString remoteText;
    QVector<PaneLineInfo> localInfos;
    QVector<PaneLineInfo> baseInfos;
    QVector<PaneLineInfo> remoteInfos;
    m_chunkStartRow.clear();
    m_chunkRowCount.clear();

    int baseLn = 1;
    int localLn = 1;
    int remoteLn = 1;
    int row = 0;
    int hunkOrdinal = 0;

    auto appendRow = [](QString &text, QVector<PaneLineInfo> &infos, const QString &line,
                        int lineNum, DiffOp op, bool filler, int hunk, bool hunkStart) {
        if (!infos.isEmpty()) {
            text.append(QLatin1Char('\n'));
        }
        text.append(line);
        PaneLineInfo info;
        info.lineNumber = lineNum;
        info.op = op;
        info.isFiller = filler;
        info.hunkIndex = hunk;
        info.isHunkStart = hunkStart;
        infos.push_back(info);
    };

    for (const MergeChunk &c : m_merge.chunks) {
        const int rows = static_cast<int>(std::max({c.baseLines.size(), c.localLines.size(), c.remoteLines.size()}));
        m_chunkStartRow.push_back(row);
        m_chunkRowCount.push_back(rows);

        DiffOp localOp = DiffOp::Equal;
        DiffOp baseOp = DiffOp::Equal;
        DiffOp remoteOp = DiffOp::Equal;
        switch (c.kind) {
        case MergeChunkKind::Unchanged:
            break;
        case MergeChunkKind::AutoLocal:
            localOp = DiffOp::Insert;
            baseOp = DiffOp::Replace;
            break;
        case MergeChunkKind::AutoRemote:
            remoteOp = DiffOp::Insert;
            baseOp = DiffOp::Replace;
            break;
        case MergeChunkKind::AutoBothIdentical:
            localOp = DiffOp::Insert;
            remoteOp = DiffOp::Insert;
            baseOp = DiffOp::Replace;
            break;
        case MergeChunkKind::Conflict:
            localOp = c.isResolved() ? DiffOp::Replace : DiffOp::Delete;
            remoteOp = c.isResolved() ? DiffOp::Replace : DiffOp::Delete;
            baseOp = DiffOp::Replace;
            break;
        }
        const int hunk = (c.kind == MergeChunkKind::Unchanged) ? -1 : hunkOrdinal++;

        for (int k = 0; k < rows; ++k) {
            const bool hs = (k == 0 && hunk >= 0);
            if (k < c.localLines.size()) {
                appendRow(localText, localInfos, c.localLines.at(k), localLn++, localOp, false, hunk, hs);
            } else {
                appendRow(localText, localInfos, QString(), -1, localOp, true, hunk, hs);
            }
            if (k < c.baseLines.size()) {
                appendRow(baseText, baseInfos, c.baseLines.at(k), baseLn++, baseOp, false, hunk, hs);
            } else {
                appendRow(baseText, baseInfos, QString(), -1, baseOp, true, hunk, hs);
            }
            if (k < c.remoteLines.size()) {
                appendRow(remoteText, remoteInfos, c.remoteLines.at(k), remoteLn++, remoteOp, false, hunk, hs);
            } else {
                appendRow(remoteText, remoteInfos, QString(), -1, remoteOp, true, hunk, hs);
            }
        }
        row += rows;
    }

    const int prevScroll = m_localPane->verticalScrollBar()->value();
    m_syncingScroll = true;
    m_localPane->setDiffContent(localText, localInfos);
    m_basePane->setDiffContent(baseText, baseInfos);
    m_remotePane->setDiffContent(remoteText, remoteInfos);
    for (CodeDiffPane *p : {m_localPane, m_basePane, m_remotePane}) {
        p->verticalScrollBar()->setValue(prevScroll);
    }
    m_syncingScroll = false;
}

void ThreeWayMergeWidget::regenerateOutput() {
    QStringList out;
    m_chunkOutputLine.clear();
    const QString localLabel = QFileInfo(m_localPath).fileName() + QStringLiteral(" (LOCAL)");
    const QString remoteLabel = QFileInfo(m_remotePath).fileName() + QStringLiteral(" (REMOTE)");
    for (const MergeChunk &c : m_merge.chunks) {
        m_chunkOutputLine.push_back(out.size());
        out.append(c.outputLines(true, localLabel, remoteLabel));
    }

    m_settingOutput = true;
    const int scroll = m_outputPane->verticalScrollBar()->value();
    m_outputPane->setPlainText(out.join(QLatin1Char('\n')));
    m_outputPane->verticalScrollBar()->setValue(scroll);
    m_settingOutput = false;
    m_outputManuallyEdited = false;
    highlightOutputMarkers();
    updateStatus();
}

void ThreeWayMergeWidget::highlightOutputMarkers() {
    QList<QTextEdit::ExtraSelection> sels;
    const bool isDark = QApplication::palette().color(QPalette::Base).lightness() < 128;
    const QColor markerBg = isDark ? QColor(130, 30, 40, 200) : QColor(255, 196, 196);
    const QColor conflictBg = isDark ? QColor(92, 66, 22, 140) : QColor(255, 240, 200);

    bool insideConflict = false;
    QTextBlock b = m_outputPane->document()->firstBlock();
    while (b.isValid()) {
        const QString t = b.text();
        const bool isMarker = t.startsWith(QLatin1String("<<<<<<< ")) ||
                              t == QLatin1String("=======") ||
                              t.startsWith(QLatin1String(">>>>>>> "));
        if (t.startsWith(QLatin1String("<<<<<<< "))) {
            insideConflict = true;
        }
        if (isMarker || insideConflict) {
            QTextEdit::ExtraSelection s;
            s.format.setBackground(isMarker ? markerBg : conflictBg);
            s.format.setProperty(QTextFormat::FullWidthSelection, true);
            s.cursor = QTextCursor(b);
            s.cursor.clearSelection();
            sels.append(s);
        }
        if (t.startsWith(QLatin1String(">>>>>>> "))) {
            insideConflict = false;
        }
        b = b.next();
    }
    m_outputPane->setExtraSelections(sels);
}

QVector<int> ThreeWayMergeWidget::conflictChunkIndices() const {
    QVector<int> idx;
    for (int i = 0; i < m_merge.chunks.size(); ++i) {
        if (m_merge.chunks[i].isConflict()) {
            idx.push_back(i);
        }
    }
    return idx;
}

int ThreeWayMergeWidget::chunkIndexForConflictOrdinal(int ordinal) const {
    const QVector<int> idx = conflictChunkIndices();
    return (ordinal >= 0 && ordinal < idx.size()) ? idx[ordinal] : -1;
}

void ThreeWayMergeWidget::updateStatus() {
    const int total = m_merge.totalConflicts;
    const int unresolved = m_merge.unresolvedConflictCount();
    if (m_merge.chunks.isEmpty()) {
        m_statusLabel->setText(tr("Choose Local, Base and Remote files, then press Merge."));
    } else if (total == 0) {
        m_statusLabel->setText(tr("No conflicts — %1 changes merged automatically. Review and save.")
                                   .arg(m_merge.autoMergedCount));
    } else {
        m_statusLabel->setText(tr("Conflict %1 of %2 — %3 unresolved, %4 auto-merged")
                                   .arg(m_currentConflict + 1)
                                   .arg(total)
                                   .arg(unresolved)
                                   .arg(m_merge.autoMergedCount));
    }

    const bool hasConflicts = total > 0;
    const bool onConflict = chunkIndexForConflictOrdinal(m_currentConflict) >= 0;
    m_prevConflictBtn->setEnabled(hasConflicts);
    m_nextConflictBtn->setEnabled(hasConflicts);
    for (QToolButton *b : {m_useLocalBtn, m_useRemoteBtn, m_useBaseBtn, m_useBothLRBtn, m_useBothRLBtn}) {
        b->setEnabled(onConflict);
    }
    m_saveBtn->setEnabled(!m_merge.chunks.isEmpty() || !m_outputPane->toPlainText().isEmpty());
}

void ThreeWayMergeWidget::focusConflict(int ordinal) {
    const int ci = chunkIndexForConflictOrdinal(ordinal);
    if (ci < 0) {
        updateStatus();
        return;
    }
    m_currentConflict = ordinal;
    const int startRow = m_chunkStartRow.value(ci, 0);
    const int rows = std::max(1, m_chunkRowCount.value(ci, 1));
    for (CodeDiffPane *p : {m_localPane, m_basePane, m_remotePane}) {
        p->setActiveHunkRange(startRow, rows);
    }
    m_localPane->scrollToRow(startRow);

    if (!m_outputManuallyEdited) {
        const int outLine = m_chunkOutputLine.value(ci, 0);
        QTextBlock blk = m_outputPane->document()->findBlockByNumber(outLine);
        if (blk.isValid()) {
            QTextCursor c(blk);
            m_outputPane->setTextCursor(c);
            m_outputPane->centerCursor();
        }
    }
    updateStatus();
}

void ThreeWayMergeWidget::nextConflict() {
    const int total = m_merge.totalConflicts;
    if (total <= 0) {
        return;
    }
    // Prefer the next unresolved conflict; fall back to cyclic navigation
    for (int step = 1; step <= total; ++step) {
        const int cand = (m_currentConflict + step) % total;
        if (!m_merge.chunks[chunkIndexForConflictOrdinal(cand)].isResolved()) {
            focusConflict(cand);
            return;
        }
    }
    focusConflict((m_currentConflict + 1) % total);
}

void ThreeWayMergeWidget::previousConflict() {
    const int total = m_merge.totalConflicts;
    if (total <= 0) {
        return;
    }
    focusConflict((m_currentConflict - 1 + total) % total);
}

void ThreeWayMergeWidget::resolveCurrent(ConflictResolution resolution) {
    const int ci = chunkIndexForConflictOrdinal(m_currentConflict);
    if (ci < 0) {
        return;
    }
    if (m_outputManuallyEdited) {
        const auto btn = QMessageBox::question(
            this, tr("Manual edits in output"),
            tr("The merged output was edited manually. Applying a resolution regenerates the output "
               "and discards those manual edits. Continue?"));
        if (btn != QMessageBox::Yes) {
            return;
        }
    }
    m_merge.chunks[ci].resolution = resolution;
    renderSources();
    regenerateOutput();
    setDirty(true);
    if (m_merge.unresolvedConflictCount() > 0) {
        nextConflict();
    } else {
        focusConflict(m_currentConflict);
    }
}

void ThreeWayMergeWidget::onOutputEdited() {
    if (m_settingOutput) {
        return;
    }
    m_outputManuallyEdited = true;
    highlightOutputMarkers();
    setDirty(true);
    updateStatus();
}

void ThreeWayMergeWidget::syncVerticalScroll(int value) {
    if (m_syncingScroll) {
        return;
    }
    m_syncingScroll = true;
    for (CodeDiffPane *p : {m_localPane, m_basePane, m_remotePane}) {
        if (p->verticalScrollBar() != sender()) {
            p->verticalScrollBar()->setValue(value);
        }
    }
    m_syncingScroll = false;
}

void ThreeWayMergeWidget::setDirty(bool dirty) {
    if (m_dirty == dirty) {
        return;
    }
    m_dirty = dirty;
    emit dirtyStateChanged(dirty);
}

bool ThreeWayMergeWidget::saveMerged() {
    QString path = outputPath();
    if (path.isEmpty()) {
        path = QFileDialog::getSaveFileName(this, tr("Save merged output"), QDir::homePath());
        if (path.isEmpty()) {
            return false;
        }
        m_outputEdit->setText(path);
    }

    const QString text = m_outputPane->toPlainText();
    const bool hasMarkers = text.contains(QLatin1String("\n=======\n")) ||
                            text.startsWith(QLatin1String("<<<<<<< ")) ||
                            text.contains(QLatin1String("\n<<<<<<< "));
    if (hasMarkers) {
        const auto btn = QMessageBox::warning(
            this, tr("Unresolved conflicts"),
            tr("The merged output still contains conflict markers (<<<<<<< / >>>>>>>).\nSave anyway?"),
            QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel);
        if (btn != QMessageBox::Save) {
            return false;
        }
    }

    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    const QByteArray encoded = DiffEngine::encodeLines(DiffEngine::splitLines(text), m_crlf, m_trailingNewline);
    if (!out.open(QIODevice::WriteOnly) || out.write(encoded) != encoded.size() || !out.commit()) {
        QMessageBox::warning(this, tr("Save error"),
                             tr("Could not save merged output to '%1':\n%2").arg(path, out.errorString()));
        return false;
    }
    m_outputEdit->addToHistory(path);
    m_savedOnce = true;
    setDirty(false);
    emit mergeSaved(path);
    return true;
}

bool ThreeWayMergeWidget::confirmSaveOrDiscard() {
    if (!m_dirty || m_merge.chunks.isEmpty()) {
        return true;
    }
    const auto btn = QMessageBox::question(
        this, tr("Unsaved merge"),
        tr("The merged result has not been saved. Save it before continuing?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (btn == QMessageBox::Save) {
        return saveMerged();
    }
    return btn == QMessageBox::Discard;
}

} // namespace comparito
