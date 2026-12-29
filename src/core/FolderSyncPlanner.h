#pragma once

#include "core/FolderEntry.h"

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

namespace comparito {

enum class FolderSyncMode {
    MirrorLeftToRight = 0,
    MirrorRightToLeft = 1,
    UpdateLeftToRight = 2,
    TwoWayMergeNewer = 3
};

enum class SyncOperation {
    None,
    CopyLeftToRight,
    OverwriteLeftToRight,
    CopyRightToLeft,
    OverwriteRightToLeft,
    DeleteLeft,
    DeleteRight,
    ConflictSkip
};

struct SyncActionItem {
    QString relativePath;
    QString leftPath;
    QString rightPath;
    qint64 leftSize = 0;
    qint64 rightSize = 0;
    QDateTime leftModified;
    QDateTime rightModified;
    SyncOperation operation = SyncOperation::None;
    bool enabled = true;
};

struct SyncExecutionResult {
    int copiedCount = 0;
    int deletedCount = 0;
    int skippedCount = 0;
    QStringList errors;
};

class FolderSyncPlanner {
public:
    static QVector<SyncActionItem> buildPlan(const FolderEntry *root,
                                             const QString &leftRoot,
                                             const QString &rightRoot,
                                             FolderSyncMode mode,
                                             bool deleteOrphans = false,
                                             int mtimeToleranceSec = 2);

    static SyncExecutionResult executePlan(const QVector<SyncActionItem> &items);

    static QString operationDisplayName(SyncOperation op);
};

} // namespace comparito
