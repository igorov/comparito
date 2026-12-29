#include "core/FolderComparator.h"

#include "core/ArchiveSupport.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace comparito {

namespace {

EntryKind detectEntryKind(const QFileInfo &fi) {
    if (fi.isSymLink()) {
        return EntryKind::Symlink;
    }
    if (fi.isDir()) {
        return EntryKind::Directory;
    }
    return EntryKind::File;
}

QMap<QString, QFileInfo> listDirectoryEntries(const QString &dirPath,
                                              const QString &parentRelPath,
                                              const FolderCompareOptions &options,
                                              const GitIgnoreMatcher *gitMatcher) {
    QMap<QString, QFileInfo> map;
    if (dirPath.isEmpty()) {
        return map;
    }
    QDir dir(dirPath);
    if (!dir.exists()) {
        return map;
    }
    QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    if (!options.ignoreHidden) {
        filters |= QDir::Hidden;
    }
    const QFileInfoList list = dir.entryInfoList(filters, QDir::Name);
    for (const QFileInfo &fi : list) {
        const QString name = fi.fileName();
        if (FolderComparator::shouldIgnore(name, options)) {
            continue;
        }
        if (options.respectGitIgnore && gitMatcher) {
            const QString rel = parentRelPath.isEmpty()
                                    ? name
                                    : (parentRelPath + QLatin1Char('/') + name);
            if (gitMatcher->isIgnored(rel, fi.isDir() && !fi.isSymLink())) {
                continue;
            }
        }
        map.insert(name, fi);
    }
    return map;
}

} // namespace

FolderComparator::FolderComparator(QObject *parent)
    : QObject(parent) {}

void FolderComparator::cancel() {
    m_cancelled.store(true, std::memory_order_relaxed);
}

bool FolderComparator::isCancelled() const {
    return m_cancelled.load(std::memory_order_relaxed);
}

bool FolderComparator::shouldIgnore(const QString &name,
                                    const FolderCompareOptions &options) {
    for (const QString &rawPattern : options.ignorePatterns) {
        const QString pattern = rawPattern.trimmed();
        if (pattern.isEmpty()) {
            continue;
        }
        const QRegularExpression rx(QRegularExpression::wildcardToRegularExpression(pattern));
        if (rx.match(name).hasMatch()) {
            return true;
        }
    }
    return false;
}

bool FolderComparator::filesAreEqualByteByByte(const QString &leftPath,
                                               const QString &rightPath,
                                               QString *errorOut) {
    QFileInfo leftFi(leftPath);
    QFileInfo rightFi(rightPath);

    if (leftFi.size() != rightFi.size()) {
        return false;
    }

    QFile leftFile(leftPath);
    if (!leftFile.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("FolderComparator", "Could not open '%1': %2")
                            .arg(leftPath, leftFile.errorString());
        }
        return false;
    }

    QFile rightFile(rightPath);
    if (!rightFile.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("FolderComparator", "Could not open '%1': %2")
                            .arg(rightPath, rightFile.errorString());
        }
        return false;
    }

    constexpr qint64 kChunkSize = 64 * 1024;
    while (!leftFile.atEnd() && !rightFile.atEnd()) {
        const QByteArray bLeft = leftFile.read(kChunkSize);
        const QByteArray bRight = rightFile.read(kChunkSize);
        if (bLeft != bRight) {
            return false;
        }
    }

    return leftFile.atEnd() && rightFile.atEnd();
}

FolderCompareResult FolderComparator::compare(const QString &leftRoot,
                                              const QString &rightRoot,
                                              const FolderCompareOptions &options) {
    m_cancelled.store(false, std::memory_order_relaxed);

    FolderCompareResult result;
    result.leftRoot = QDir::cleanPath(leftRoot);
    result.rightRoot = QDir::cleanPath(rightRoot);
    result.effectiveLeftRoot = result.leftRoot;
    result.effectiveRightRoot = result.rightRoot;

    const QFileInfo leftFi(result.leftRoot);
    const QFileInfo rightFi(result.rightRoot);

    if (ArchiveSupport::isSupportedArchivePath(result.leftRoot)) {
        result.leftIsArchive = true;
        result.leftArchiveTempDir = std::make_shared<QTemporaryDir>();
        if (!result.leftArchiveTempDir->isValid()) {
            result.errorMessage = QCoreApplication::translate(
                "FolderComparator", "Could not create temporary directory to extract left archive.");
            return result;
        }
        emit progressUpdated(0, QCoreApplication::translate("FolderComparator", "Extracting %1...")
                                    .arg(leftFi.fileName()));
        QString archErr;
        if (!ArchiveSupport::extractArchiveToDir(result.leftRoot, result.leftArchiveTempDir->path(), &archErr)) {
            result.errorMessage = archErr;
            return result;
        }
        result.effectiveLeftRoot = result.leftArchiveTempDir->path();
    } else if (!leftFi.exists() || !leftFi.isDir()) {
        result.errorMessage = QCoreApplication::translate(
                                  "FolderComparator",
                                  "Left path does not exist or is not a folder/archive: %1")
                                  .arg(result.leftRoot);
        return result;
    }

    if (ArchiveSupport::isSupportedArchivePath(result.rightRoot)) {
        result.rightIsArchive = true;
        result.rightArchiveTempDir = std::make_shared<QTemporaryDir>();
        if (!result.rightArchiveTempDir->isValid()) {
            result.errorMessage = QCoreApplication::translate(
                "FolderComparator", "Could not create temporary directory to extract right archive.");
            return result;
        }
        emit progressUpdated(0, QCoreApplication::translate("FolderComparator", "Extracting %1...")
                                    .arg(rightFi.fileName()));
        QString archErr;
        if (!ArchiveSupport::extractArchiveToDir(result.rightRoot, result.rightArchiveTempDir->path(), &archErr)) {
            result.errorMessage = archErr;
            return result;
        }
        result.effectiveRightRoot = result.rightArchiveTempDir->path();
    } else if (!rightFi.exists() || !rightFi.isDir()) {
        result.errorMessage = QCoreApplication::translate(
                                  "FolderComparator",
                                  "Right path does not exist or is not a folder/archive: %1")
                                  .arg(result.rightRoot);
        return result;
    }

    result.root = std::make_unique<FolderEntry>();
    result.root->name = QStringLiteral("/");
    result.root->relativePath = QString();
    result.root->leftPath = result.effectiveLeftRoot;
    result.root->rightPath = result.effectiveRightRoot;
    result.root->kind = EntryKind::Directory;
    result.root->leftKind = EntryKind::Directory;
    result.root->rightKind = EntryKind::Directory;
    result.root->leftExists = true;
    result.root->rightExists = true;

    GitIgnoreMatcher leftGit;
    GitIgnoreMatcher rightGit;
    int scannedCount = 0;
    scanDirectory(result.root.get(),
                  result.effectiveLeftRoot,
                  result.effectiveRightRoot,
                  options,
                  leftGit,
                  rightGit,
                  scannedCount);

    if (isCancelled()) {
        result.cancelled = true;
    }

    aggregateCounts(result.root.get());
    return result;
}

void FolderComparator::scanDirectory(FolderEntry *dirNode,
                                     const QString &leftDir,
                                     const QString &rightDir,
                                     const FolderCompareOptions &options,
                                     const GitIgnoreMatcher &parentLeftGit,
                                     const GitIgnoreMatcher &parentRightGit,
                                     int &scannedCount) {
    if (isCancelled()) {
        return;
    }

    GitIgnoreMatcher leftGit = parentLeftGit;
    GitIgnoreMatcher rightGit = parentRightGit;
    if (options.respectGitIgnore) {
        if (!leftDir.isEmpty()) {
            leftGit.addRulesFromFile(QDir(leftDir).filePath(QStringLiteral(".gitignore")),
                                     dirNode->relativePath);
        }
        if (!rightDir.isEmpty()) {
            rightGit.addRulesFromFile(QDir(rightDir).filePath(QStringLiteral(".gitignore")),
                                      dirNode->relativePath);
        }
    }

    const QMap<QString, QFileInfo> leftEntries =
        listDirectoryEntries(leftDir, dirNode->relativePath, options, &leftGit);
    const QMap<QString, QFileInfo> rightEntries =
        listDirectoryEntries(rightDir, dirNode->relativePath, options, &rightGit);

    QSet<QString> allNamesSet;
    for (auto it = leftEntries.constBegin(); it != leftEntries.constEnd(); ++it) {
        allNamesSet.insert(it.key());
    }
    for (auto it = rightEntries.constBegin(); it != rightEntries.constEnd(); ++it) {
        allNamesSet.insert(it.key());
    }

    QStringList allNames = allNamesSet.values();
    std::sort(allNames.begin(), allNames.end(), [](const QString &a, const QString &b) {
        return QString::localeAwareCompare(a, b) < 0;
    });

    for (const QString &name : allNames) {
        if (isCancelled()) {
            return;
        }

        auto child = std::make_unique<FolderEntry>();
        child->name = name;
        child->relativePath = dirNode->relativePath.isEmpty()
                                  ? name
                                  : (dirNode->relativePath + QLatin1Char('/') + name);
        child->parent = dirNode;

        const bool inLeft = leftEntries.contains(name);
        const bool inRight = rightEntries.contains(name);
        child->leftExists = inLeft;
        child->rightExists = inRight;

        if (inLeft) {
            const QFileInfo &fi = leftEntries[name];
            child->leftPath = fi.absoluteFilePath();
            child->leftKind = detectEntryKind(fi);
            child->leftSize = fi.isFile() ? fi.size() : 0;
            child->leftModified = fi.lastModified();
        }
        if (inRight) {
            const QFileInfo &fi = rightEntries[name];
            child->rightPath = fi.absoluteFilePath();
            child->rightKind = detectEntryKind(fi);
            child->rightSize = fi.isFile() ? fi.size() : 0;
            child->rightModified = fi.lastModified();
        }

        ++scannedCount;
        if (scannedCount % 25 == 0 || scannedCount <= 20) {
            emit progressUpdated(scannedCount, child->relativePath);
        }

        if (inLeft && !inRight) {
            child->kind = child->leftKind;
            child->status = CompareStatus::LeftOnly;
            if (child->kind == EntryKind::Directory) {
                scanDirectory(child.get(), child->leftPath, QString(), options, leftGit, rightGit, scannedCount);
            }
        } else if (!inLeft && inRight) {
            child->kind = child->rightKind;
            child->status = CompareStatus::RightOnly;
            if (child->kind == EntryKind::Directory) {
                scanDirectory(child.get(), QString(), child->rightPath, options, leftGit, rightGit, scannedCount);
            }
        } else {
            if (child->leftKind != child->rightKind) {
                child->kind = child->leftKind;
                child->status = CompareStatus::TypeMismatch;
            } else if (child->leftKind == EntryKind::Directory) {
                child->kind = EntryKind::Directory;
                scanDirectory(child.get(), child->leftPath, child->rightPath, options, leftGit, rightGit, scannedCount);
            } else if (child->leftKind == EntryKind::Symlink) {
                child->kind = EntryKind::Symlink;
                const QString lt = QFileInfo(child->leftPath).symLinkTarget();
                const QString rt = QFileInfo(child->rightPath).symLinkTarget();
                child->status = (lt == rt) ? CompareStatus::Identical : CompareStatus::Modified;
            } else {
                child->kind = EntryKind::File;
                if (options.mode == FolderCompareMode::SizeAndMtime) {
                    const qint64 dt = std::abs(child->leftModified.secsTo(child->rightModified));
                    const bool same = (child->leftSize == child->rightSize) &&
                                      (dt <= options.mtimeToleranceSeconds);
                    child->status = same ? CompareStatus::Identical : CompareStatus::Modified;
                } else {
                    QString err;
                    const bool same = filesAreEqualByteByByte(child->leftPath, child->rightPath, &err);
                    if (!err.isEmpty()) {
                        child->status = CompareStatus::Error;
                        child->errorMessage = err;
                    } else {
                        child->status = same ? CompareStatus::Identical : CompareStatus::Modified;
                    }
                }
            }
        }

        dirNode->children.push_back(std::move(child));
    }

    // Ordenar colocando carpetas primero
    std::stable_sort(dirNode->children.begin(),
                     dirNode->children.end(),
                     [](const std::unique_ptr<FolderEntry> &a,
                        const std::unique_ptr<FolderEntry> &b) {
                         const bool aDir = (a->kind == EntryKind::Directory);
                         const bool bDir = (b->kind == EntryKind::Directory);
                         if (aDir != bDir) {
                             return aDir;
                         }
                         return QString::localeAwareCompare(a->name, b->name) < 0;
                     });
}

void FolderComparator::aggregateCounts(FolderEntry *dirNode) {
    if (!dirNode) {
        return;
    }

    dirNode->modifiedCount = 0;
    dirNode->leftOnlyCount = 0;
    dirNode->rightOnlyCount = 0;
    dirNode->identicalCount = 0;
    dirNode->typeMismatchCount = 0;
    dirNode->errorCount = 0;

    for (auto &childPtr : dirNode->children) {
        FolderEntry *child = childPtr.get();
        if (child->kind == EntryKind::Directory) {
            aggregateCounts(child);
            dirNode->modifiedCount += child->modifiedCount;
            dirNode->leftOnlyCount += child->leftOnlyCount;
            dirNode->rightOnlyCount += child->rightOnlyCount;
            dirNode->identicalCount += child->identicalCount;
            dirNode->typeMismatchCount += child->typeMismatchCount;
            dirNode->errorCount += child->errorCount;
        } else {
            switch (child->status) {
            case CompareStatus::Identical:
                ++dirNode->identicalCount;
                break;
            case CompareStatus::Modified:
                ++dirNode->modifiedCount;
                break;
            case CompareStatus::LeftOnly:
                ++dirNode->leftOnlyCount;
                break;
            case CompareStatus::RightOnly:
                ++dirNode->rightOnlyCount;
                break;
            case CompareStatus::TypeMismatch:
                ++dirNode->typeMismatchCount;
                break;
            case CompareStatus::Error:
                ++dirNode->errorCount;
                break;
            }
        }
    }

    if (dirNode->leftExists && !dirNode->rightExists) {
        dirNode->status = CompareStatus::LeftOnly;
    } else if (!dirNode->leftExists && dirNode->rightExists) {
        dirNode->status = CompareStatus::RightOnly;
    } else if (dirNode->errorCount > 0) {
        dirNode->status = CompareStatus::Error;
    } else if (dirNode->totalDiffCount() > 0) {
        dirNode->status = CompareStatus::Modified;
    } else {
        dirNode->status = CompareStatus::Identical;
    }
}

} // namespace comparito
