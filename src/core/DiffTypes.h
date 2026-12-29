#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace comparito {

enum class DiffOp {
    Equal,
    Insert,
    Delete,
    Replace
};

enum class MergeDirection {
    LeftToRight,
    RightToLeft
};

struct InlineSpan {
    int start = 0;
    int length = 0;
};

struct AlignedDiffRow {
    DiffOp op = DiffOp::Equal;
    int leftLineNumber = -1;   // -1 si es hueco de alineacion
    int rightLineNumber = -1;  // -1 si es hueco de alineacion
    QString leftText;
    QString rightText;
    QVector<InlineSpan> leftChangedSpans;
    QVector<InlineSpan> rightChangedSpans;
};

struct DiffHunk {
    int startRow = 0;
    int rowCount = 0;
};

struct DiffOptions {
    bool ignoreTrailingWhitespace = false;
    bool ignoreAllWhitespace = false;
    bool computeInlineDiff = true;
};

struct BinaryDiffInfo {
    qint64 leftSize = 0;
    qint64 rightSize = 0;
    QDateTime leftModified;
    QDateTime rightModified;
    QByteArray leftSha256;
    QByteArray rightSha256;
    qint64 firstDiffOffset = -1; // -1 si son identicos
    QByteArray leftSample;
    QByteArray rightSample;
    bool identical = false;
};

struct DiffStats {
    int addedLines = 0;
    int deletedLines = 0;
    int modifiedLines = 0;
    int equalLines = 0;
};

struct FileDiffResult {
    QString leftPath;
    QString rightPath;
    bool leftExists = false;
    bool rightExists = false;
    bool isBinary = false;
    bool identical = false;
    QString errorMessage;
    QVector<AlignedDiffRow> rows;
    QVector<DiffHunk> hunks;
    DiffStats stats;
    BinaryDiffInfo binaryInfo;
};

} // namespace comparito
