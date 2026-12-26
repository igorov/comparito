#pragma once

#include <QDateTime>
#include <QString>
#include <QtGlobal>

#include <memory>
#include <vector>

namespace comparito {

enum class EntryKind {
    Directory,
    File,
    Symlink
};

enum class CompareStatus {
    Identical,
    Modified,
    LeftOnly,
    RightOnly,
    TypeMismatch,
    Error
};

struct FolderEntry {
    QString name;
    QString relativePath;
    QString leftPath;
    QString rightPath;

    EntryKind kind = EntryKind::File;
    EntryKind leftKind = EntryKind::File;
    EntryKind rightKind = EntryKind::File;
    bool leftExists = false;
    bool rightExists = false;

    qint64 leftSize = 0;
    qint64 rightSize = 0;
    QDateTime leftModified;
    QDateTime rightModified;

    CompareStatus status = CompareStatus::Identical;
    QString errorMessage;

    // Contadores agregados (relevantes para directorios)
    int modifiedCount = 0;
    int leftOnlyCount = 0;
    int rightOnlyCount = 0;
    int identicalCount = 0;
    int typeMismatchCount = 0;
    int errorCount = 0;

    FolderEntry *parent = nullptr;
    std::vector<std::unique_ptr<FolderEntry>> children;

    int rowInParent() const {
        if (!parent) {
            return 0;
        }
        for (size_t i = 0; i < parent->children.size(); ++i) {
            if (parent->children[i].get() == this) {
                return static_cast<int>(i);
            }
        }
        return 0;
    }

    int totalDiffCount() const {
        return modifiedCount + leftOnlyCount + rightOnlyCount + typeMismatchCount + errorCount;
    }
};

} // namespace comparito
