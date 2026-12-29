#pragma once

#include "core/FolderEntry.h"
#include "core/GitIgnoreMatcher.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>

#include <atomic>
#include <memory>

namespace comparito {

enum class FolderCompareMode {
    ByteByByte,
    SizeAndMtime
};

struct FolderCompareOptions {
    FolderCompareMode mode = FolderCompareMode::ByteByByte;
    QStringList ignorePatterns = {
        QStringLiteral(".git"),
        QStringLiteral("build"),
        QStringLiteral("target"),
        QStringLiteral("node_modules"),
        QStringLiteral("__pycache__")
    };
    bool ignoreHidden = false;
    bool respectGitIgnore = true;
    int mtimeToleranceSeconds = 2;
};

struct FolderCompareResult {
    QString leftRoot;
    QString rightRoot;
    QString effectiveLeftRoot;
    QString effectiveRightRoot;
    std::shared_ptr<QTemporaryDir> leftArchiveTempDir;
    std::shared_ptr<QTemporaryDir> rightArchiveTempDir;
    bool leftIsArchive = false;
    bool rightIsArchive = false;
    std::unique_ptr<FolderEntry> root;
    bool cancelled = false;
    QString errorMessage;
};

class FolderComparator : public QObject {
    Q_OBJECT

public:
    explicit FolderComparator(QObject *parent = nullptr);

    FolderCompareResult compare(const QString &leftRoot,
                                const QString &rightRoot,
                                const FolderCompareOptions &options = FolderCompareOptions{});

    void cancel();
    bool isCancelled() const;

    static bool filesAreEqualByteByByte(const QString &leftPath,
                                        const QString &rightPath,
                                        QString *errorOut = nullptr);

    static bool shouldIgnore(const QString &name,
                             const FolderCompareOptions &options);

    static void aggregateCounts(FolderEntry *dirNode);

signals:
    void progressUpdated(int scannedEntries, const QString &currentRelativePath);

private:
    void scanDirectory(FolderEntry *dirNode,
                       const QString &leftDir,
                       const QString &rightDir,
                       const FolderCompareOptions &options,
                       const GitIgnoreMatcher &leftGitIgnore,
                       const GitIgnoreMatcher &rightGitIgnore,
                       int &scannedCount);

    std::atomic_bool m_cancelled{false};
};

} // namespace comparito
