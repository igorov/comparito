#include "core/FolderSyncPlanner.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cmath>

namespace comparito {

namespace {

void collectActionsRecursive(const FolderEntry *node,
                             const QString &leftRoot,
                             const QString &rightRoot,
                             FolderSyncMode mode,
                             bool deleteOrphans,
                             int mtimeToleranceSec,
                             QVector<SyncActionItem> &out) {
    if (!node) {
        return;
    }

    for (const auto &childPtr : node->children) {
        const FolderEntry *e = childPtr.get();
        if (e->kind == EntryKind::Directory) {
            collectActionsRecursive(e, leftRoot, rightRoot, mode, deleteOrphans, mtimeToleranceSec, out);
            continue;
        }
        if (e->kind != EntryKind::File || e->status == CompareStatus::Identical) {
            continue;
        }

        SyncActionItem item;
        item.relativePath = e->relativePath;
        item.leftPath = e->leftPath.isEmpty() ? QDir(leftRoot).filePath(e->relativePath) : e->leftPath;
        item.rightPath = e->rightPath.isEmpty() ? QDir(rightRoot).filePath(e->relativePath) : e->rightPath;
        item.leftSize = e->leftSize;
        item.rightSize = e->rightSize;
        item.leftModified = e->leftModified;
        item.rightModified = e->rightModified;
        item.enabled = true;

        switch (mode) {
        case FolderSyncMode::MirrorLeftToRight:
            if (e->status == CompareStatus::LeftOnly) {
                item.operation = SyncOperation::CopyLeftToRight;
            } else if (e->status == CompareStatus::Modified) {
                item.operation = SyncOperation::OverwriteLeftToRight;
            } else if (e->status == CompareStatus::RightOnly && deleteOrphans) {
                item.operation = SyncOperation::DeleteRight;
            }
            break;

        case FolderSyncMode::MirrorRightToLeft:
            if (e->status == CompareStatus::RightOnly) {
                item.operation = SyncOperation::CopyRightToLeft;
            } else if (e->status == CompareStatus::Modified) {
                item.operation = SyncOperation::OverwriteRightToLeft;
            } else if (e->status == CompareStatus::LeftOnly && deleteOrphans) {
                item.operation = SyncOperation::DeleteLeft;
            }
            break;

        case FolderSyncMode::UpdateLeftToRight:
            if (e->status == CompareStatus::LeftOnly) {
                item.operation = SyncOperation::CopyLeftToRight;
            } else if (e->status == CompareStatus::Modified) {
                const qint64 secs = e->rightModified.secsTo(e->leftModified);
                if (!e->rightModified.isValid() || secs > mtimeToleranceSec) {
                    item.operation = SyncOperation::OverwriteLeftToRight;
                }
            }
            break;

        case FolderSyncMode::TwoWayMergeNewer:
            if (e->status == CompareStatus::LeftOnly) {
                item.operation = SyncOperation::CopyLeftToRight;
            } else if (e->status == CompareStatus::RightOnly) {
                item.operation = SyncOperation::CopyRightToLeft;
            } else if (e->status == CompareStatus::Modified) {
                const qint64 secs = e->rightModified.secsTo(e->leftModified);
                if (secs > mtimeToleranceSec) {
                    item.operation = SyncOperation::OverwriteLeftToRight;
                } else if (secs < -mtimeToleranceSec) {
                    item.operation = SyncOperation::OverwriteRightToLeft;
                } else {
                    item.operation = SyncOperation::ConflictSkip;
                    item.enabled = false;
                }
            }
            break;
        }

        if (item.operation != SyncOperation::None) {
            out.push_back(std::move(item));
        }
    }
}

bool copyReplacing(const QString &src, const QString &dst, QString &errOut) {
    const QFileInfo dstFi(dst);
    QDir().mkpath(dstFi.absolutePath());
    if (QFile::exists(dst)) {
        if (!QFile::remove(dst)) {
            errOut = QCoreApplication::translate(
                         "FolderSyncPlanner",
                         "Could not overwrite '%1'.")
                         .arg(dst);
            return false;
        }
    }
    if (!QFile::copy(src, dst)) {
        errOut = QCoreApplication::translate(
                     "FolderSyncPlanner",
                     "Failed copying '%1' to '%2'.")
                     .arg(src, dst);
        return false;
    }
    return true;
}

} // namespace

QVector<SyncActionItem> FolderSyncPlanner::buildPlan(const FolderEntry *root,
                                                     const QString &leftRoot,
                                                     const QString &rightRoot,
                                                     FolderSyncMode mode,
                                                     bool deleteOrphans,
                                                     int mtimeToleranceSec) {
    QVector<SyncActionItem> items;
    collectActionsRecursive(root, leftRoot, rightRoot, mode, deleteOrphans, mtimeToleranceSec, items);
    return items;
}

SyncExecutionResult FolderSyncPlanner::executePlan(const QVector<SyncActionItem> &items) {
    SyncExecutionResult res;

    for (const SyncActionItem &item : items) {
        if (!item.enabled || item.operation == SyncOperation::None ||
            item.operation == SyncOperation::ConflictSkip) {
            ++res.skippedCount;
            continue;
        }

        QString err;
        switch (item.operation) {
        case SyncOperation::CopyLeftToRight:
        case SyncOperation::OverwriteLeftToRight:
            if (copyReplacing(item.leftPath, item.rightPath, err)) {
                ++res.copiedCount;
            } else {
                res.errors.append(err);
            }
            break;

        case SyncOperation::CopyRightToLeft:
        case SyncOperation::OverwriteRightToLeft:
            if (copyReplacing(item.rightPath, item.leftPath, err)) {
                ++res.copiedCount;
            } else {
                res.errors.append(err);
            }
            break;

        case SyncOperation::DeleteLeft:
            if (QFile::exists(item.leftPath)) {
                if (QFile::remove(item.leftPath)) {
                    ++res.deletedCount;
                } else {
                    res.errors.append(
                        QCoreApplication::translate("FolderSyncPlanner", "Could not delete '%1'.")
                            .arg(item.leftPath));
                }
            }
            break;

        case SyncOperation::DeleteRight:
            if (QFile::exists(item.rightPath)) {
                if (QFile::remove(item.rightPath)) {
                    ++res.deletedCount;
                } else {
                    res.errors.append(
                        QCoreApplication::translate("FolderSyncPlanner", "Could not delete '%1'.")
                            .arg(item.rightPath));
                }
            }
            break;

        case SyncOperation::None:
        case SyncOperation::ConflictSkip:
            ++res.skippedCount;
            break;
        }
    }

    return res;
}

QString FolderSyncPlanner::operationDisplayName(SyncOperation op) {
    switch (op) {
    case SyncOperation::None:
        return QCoreApplication::translate("FolderSyncPlanner", "No action");
    case SyncOperation::CopyLeftToRight:
        return QCoreApplication::translate("FolderSyncPlanner", "Copy →");
    case SyncOperation::OverwriteLeftToRight:
        return QCoreApplication::translate("FolderSyncPlanner", "Overwrite →");
    case SyncOperation::CopyRightToLeft:
        return QCoreApplication::translate("FolderSyncPlanner", "← Copy");
    case SyncOperation::OverwriteRightToLeft:
        return QCoreApplication::translate("FolderSyncPlanner", "← Overwrite");
    case SyncOperation::DeleteLeft:
        return QCoreApplication::translate("FolderSyncPlanner", "Delete Left");
    case SyncOperation::DeleteRight:
        return QCoreApplication::translate("FolderSyncPlanner", "Delete Right");
    case SyncOperation::ConflictSkip:
        return QCoreApplication::translate("FolderSyncPlanner", "Conflict (same date)");
    }
    return {};
}

} // namespace comparito
