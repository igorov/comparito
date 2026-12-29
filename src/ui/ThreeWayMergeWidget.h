#pragma once

#include "core/ThreeWayMergeEngine.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QToolButton;

namespace comparito {

class CodeDiffPane;
class PathHistoryCombo;
class SyntaxHighlighter;

class ThreeWayMergeWidget : public QWidget {
    Q_OBJECT

public:
    explicit ThreeWayMergeWidget(QWidget *parent = nullptr);

    bool loadFiles(const QString &localPath,
                   const QString &basePath,
                   const QString &remotePath,
                   const QString &outputPath = QString());

    bool hasUnsavedChanges() const { return m_dirty; }
    bool wasSaved() const { return m_savedOnce; }
    int unresolvedConflicts() const { return m_merge.unresolvedConflictCount(); }
    bool confirmSaveOrDiscard();
    QString outputPath() const;
    QString mergedText() const;

public slots:
    bool saveMerged();
    void nextConflict();
    void previousConflict();
    void resolveCurrent(ConflictResolution resolution);

signals:
    void mergeSaved(const QString &outputPath);
    void dirtyStateChanged(bool dirty);
    void titleChanged(const QString &title);

private slots:
    void onLoadClicked();
    void onOutputEdited();
    void syncVerticalScroll(int value);

private:
    void renderSources();
    void regenerateOutput();
    void updateStatus();
    void focusConflict(int conflictOrdinal);
    int chunkIndexForConflictOrdinal(int ordinal) const;
    QVector<int> conflictChunkIndices() const;
    void highlightOutputMarkers();
    void setDirty(bool dirty);

    PathHistoryCombo *m_localEdit = nullptr;
    PathHistoryCombo *m_baseEdit = nullptr;
    PathHistoryCombo *m_remoteEdit = nullptr;
    PathHistoryCombo *m_outputEdit = nullptr;
    QPushButton *m_loadBtn = nullptr;

    QLabel *m_statusLabel = nullptr;
    QCheckBox *m_showBaseCheck = nullptr;
    QToolButton *m_prevConflictBtn = nullptr;
    QToolButton *m_nextConflictBtn = nullptr;
    QToolButton *m_useLocalBtn = nullptr;
    QToolButton *m_useRemoteBtn = nullptr;
    QToolButton *m_useBothLRBtn = nullptr;
    QToolButton *m_useBothRLBtn = nullptr;
    QToolButton *m_useBaseBtn = nullptr;
    QToolButton *m_saveBtn = nullptr;

    QSplitter *m_vSplitter = nullptr;
    QSplitter *m_sourcesSplitter = nullptr;
    QWidget *m_baseContainer = nullptr;
    CodeDiffPane *m_localPane = nullptr;
    CodeDiffPane *m_basePane = nullptr;
    CodeDiffPane *m_remotePane = nullptr;
    QPlainTextEdit *m_outputPane = nullptr;
    SyntaxHighlighter *m_outputHighlighter = nullptr;

    QString m_localPath;
    QString m_basePath;
    QString m_remotePath;
    ThreeWayMergeResult m_merge;
    QVector<int> m_chunkStartRow;     // aligned row in source panes
    QVector<int> m_chunkRowCount;
    QVector<int> m_chunkOutputLine;   // first output line (0-based)
    int m_currentConflict = -1;       // ordinal among conflicts
    bool m_crlf = false;
    bool m_trailingNewline = true;
    bool m_dirty = false;
    bool m_outputManuallyEdited = false;
    bool m_savedOnce = false;
    bool m_settingOutput = false;
    bool m_syncingScroll = false;
};

} // namespace comparito
