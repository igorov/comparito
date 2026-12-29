#pragma once

#include "core/FolderEntry.h"

#include <QObject>
#include <QString>
#include <QStringList>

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
    int mtimeToleranceSeconds = 2;
};

struct FolderCompareResult {
    QString leftRoot;
    QString rightRoot;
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
                       int &scannedCount);

    std::atomic_bool m_cancelled{false};
};

} // namespace comparito
