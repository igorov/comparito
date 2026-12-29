#pragma once

#include "core/DiffTypes.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace comparito {

class DiffEngine {
public:
    static bool isBinaryData(const QByteArray &sample);

    static FileDiffResult compareFiles(const QString &leftPath,
                                       const QString &rightPath,
                                       const DiffOptions &options = DiffOptions{});

    static FileDiffResult compareTextLines(const QStringList &leftLines,
                                           const QStringList &rightLines,
                                           const DiffOptions &options = DiffOptions{});

    static FileDiffResult compareTexts(const QString &leftText,
                                       const QString &rightText,
                                       const DiffOptions &options = DiffOptions{});

    static BinaryDiffInfo compareBinaryFiles(const QString &leftPath,
                                             const QString &rightPath,
                                             QString *errorOut = nullptr);

    static void computeInlineSpans(const QString &leftLine,
                                   const QString &rightLine,
                                   QVector<InlineSpan> &leftSpans,
                                   QVector<InlineSpan> &rightSpans);

    static QString formatUnifiedDiff(const FileDiffResult &result,
                                     const QString &leftLabel = QString(),
                                     const QString &rightLabel = QString(),
                                     int contextLines = 3);

    static QStringList applyDiffRows(const FileDiffResult &diff,
                                     const QStringList &leftLines,
                                     const QStringList &rightLines,
                                     int startRow,
                                     int endRowInclusive,
                                     MergeDirection direction);

    static int hunkIndexForRow(const FileDiffResult &diff, int row);

    static void detectTextFormat(const QByteArray &rawBytes,
                                 bool &usesCrLfOut,
                                 bool &hasTrailingNewlineOut);

    static QByteArray encodeLines(const QStringList &lines,
                                  bool usesCrLf,
                                  bool hasTrailingNewline);

    static QStringList splitLines(const QString &text);
    static QString decodeBytes(const QByteArray &data);
};

} // namespace comparito
