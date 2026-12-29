#pragma once

#include "core/DiffTypes.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace comparito {

enum class MergeChunkKind {
    Unchanged,
    AutoLocal,
    AutoRemote,
    AutoBothIdentical,
    Conflict
};

enum class ConflictResolution {
    Unresolved,
    TakeLocal,
    TakeRemote,
    TakeBase,
    TakeLocalThenRemote,
    TakeRemoteThenLocal
};

struct MergeChunk {
    MergeChunkKind kind = MergeChunkKind::Unchanged;
    QStringList baseLines;
    QStringList localLines;
    QStringList remoteLines;
    ConflictResolution resolution = ConflictResolution::Unresolved;

    bool isConflict() const { return kind == MergeChunkKind::Conflict; }
    bool isResolved() const { return kind != MergeChunkKind::Conflict || resolution != ConflictResolution::Unresolved; }
    QStringList outputLines(bool insertConflictMarkers = true,
                            const QString &localLabel = QStringLiteral("LOCAL"),
                            const QString &remoteLabel = QStringLiteral("REMOTE")) const;
};

struct ThreeWayMergeResult {
    QVector<MergeChunk> chunks;
    int autoMergedCount = 0;
    int totalConflicts = 0;

    int unresolvedConflictCount() const;
    QStringList composeMergedLines(bool insertConflictMarkers = true,
                                   const QString &localLabel = QStringLiteral("LOCAL"),
                                   const QString &remoteLabel = QStringLiteral("REMOTE")) const;
};

class ThreeWayMergeEngine {
public:
    static ThreeWayMergeResult mergeLines(const QStringList &baseLines,
                                          const QStringList &localLines,
                                          const QStringList &remoteLines,
                                          const DiffOptions &options = DiffOptions{});

    static ThreeWayMergeResult mergeFiles(const QString &basePath,
                                          const QString &localPath,
                                          const QString &remotePath,
                                          const DiffOptions &options = DiffOptions{},
                                          QString *errorOut = nullptr);
};

} // namespace comparito
