#include "core/DiffEngine.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringDecoder>
#else
#include <QTextCodec>
#endif

#include <algorithm>
#include <vector>

namespace comparito {

namespace {

enum class RawEditKind {
    Equal,
    Delete,
    Insert
};

struct RawEdit {
    RawEditKind kind;
    int leftIndex;  // -1 para Insert
    int rightIndex; // -1 para Delete
};

QString normalizeLine(const QString &line, const DiffOptions &options) {
    if (options.ignoreAllWhitespace) {
        QString out;
        out.reserve(line.size());
        for (const QChar &ch : line) {
            if (!ch.isSpace()) {
                out.append(ch);
            }
        }
        return out;
    }
    if (options.ignoreTrailingWhitespace) {
        int end = line.size();
        while (end > 0 && line.at(end - 1).isSpace()) {
            --end;
        }
        return line.left(end);
    }
    return line;
}

template <typename Item, typename EqualFn>
std::vector<RawEdit> computeMyersEdits(const std::vector<Item> &a,
                                       const std::vector<Item> &b,
                                       EqualFn eq,
                                       int maxDistance = 4096) {
    const int n = static_cast<int>(a.size());
    const int m = static_cast<int>(b.size());

    // Recortar prefijo y sufijo comun para acelerar el algoritmo
    int prefix = 0;
    while (prefix < n && prefix < m && eq(a[prefix], b[prefix])) {
        ++prefix;
    }

    int suffix = 0;
    while (suffix < (n - prefix) && suffix < (m - prefix) &&
           eq(a[n - 1 - suffix], b[m - 1 - suffix])) {
        ++suffix;
    }

    std::vector<RawEdit> edits;
    edits.reserve(static_cast<size_t>(n + m));

    for (int i = 0; i < prefix; ++i) {
        edits.push_back({RawEditKind::Equal, i, i});
    }

    const int nMid = n - prefix - suffix;
    const int mMid = m - prefix - suffix;

    if (nMid == 0) {
        for (int j = 0; j < mMid; ++j) {
            edits.push_back({RawEditKind::Insert, -1, prefix + j});
        }
    } else if (mMid == 0) {
        for (int i = 0; i < nMid; ++i) {
            edits.push_back({RawEditKind::Delete, prefix + i, -1});
        }
    } else {
        const int maxD = std::min(nMid + mMid, maxDistance);
        const int offset = maxD;
        const int vSize = 2 * maxD + 1;

        std::vector<int> v(static_cast<size_t>(vSize), 0);
        std::vector<std::vector<int>> trace;
        trace.reserve(static_cast<size_t>(std::min(maxD + 1, 256)));

        bool found = false;
        int finalD = 0;

        for (int d = 0; d <= maxD; ++d) {
            trace.push_back(v);
            for (int k = -d; k <= d; k += 2) {
                int x = 0;
                if (k == -d || (k != d && v[static_cast<size_t>(offset + k - 1)] <
                                              v[static_cast<size_t>(offset + k + 1)])) {
                    x = v[static_cast<size_t>(offset + k + 1)];
                } else {
                    x = v[static_cast<size_t>(offset + k - 1)] + 1;
                }
                int y = x - k;
                while (x < nMid && y < mMid && eq(a[prefix + x], b[prefix + y])) {
                    ++x;
                    ++y;
                }
                v[static_cast<size_t>(offset + k)] = x;
                if (x >= nMid && y >= mMid) {
                    found = true;
                    finalD = d;
                    break;
                }
            }
            if (found) {
                break;
            }
        }

        if (!found) {
            // Fallback seguro cuando los archivos son radicalmente distintos y muy grandes
            for (int i = 0; i < nMid; ++i) {
                edits.push_back({RawEditKind::Delete, prefix + i, -1});
            }
            for (int j = 0; j < mMid; ++j) {
                edits.push_back({RawEditKind::Insert, -1, prefix + j});
            }
        } else {
            std::vector<RawEdit> midEdits;
            int x = nMid;
            int y = mMid;

            for (int d = finalD; d >= 0; --d) {
                const auto &prevV = trace[static_cast<size_t>(d)];
                const int k = x - y;
                int prevK = 0;
                if (k == -d || (k != d && prevV[static_cast<size_t>(offset + k - 1)] <
                                              prevV[static_cast<size_t>(offset + k + 1)])) {
                    prevK = k + 1;
                } else {
                    prevK = k - 1;
                }

                const int prevX = prevV[static_cast<size_t>(offset + prevK)];
                const int prevY = prevX - prevK;

                while (x > prevX && y > prevY) {
                    --x;
                    --y;
                    midEdits.push_back({RawEditKind::Equal, prefix + x, prefix + y});
                }

                if (d > 0) {
                    if (x == prevX) {
                        --y;
                        midEdits.push_back({RawEditKind::Insert, -1, prefix + y});
                    } else {
                        --x;
                        midEdits.push_back({RawEditKind::Delete, prefix + x, -1});
                    }
                }
            }

            std::reverse(midEdits.begin(), midEdits.end());
            edits.insert(edits.end(), midEdits.begin(), midEdits.end());
        }
    }

    for (int s = 0; s < suffix; ++s) {
        edits.push_back({RawEditKind::Equal, n - suffix + s, m - suffix + s});
    }

    return edits;
}

void appendSpan(QVector<InlineSpan> &spans, int start, int length) {
    if (length <= 0) {
        return;
    }
    if (!spans.isEmpty() && spans.last().start + spans.last().length == start) {
        spans.last().length += length;
    } else {
        spans.push_back({start, length});
    }
}

bool readFileForDiff(const QString &path,
                     QByteArray &contentOut,
                     bool &isBinaryOut,
                     QString &errorOut) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        errorOut = QCoreApplication::translate("DiffEngine", "Could not open '%1': %2")
                       .arg(path, file.errorString());
        return false;
    }
    const QByteArray sample = file.peek(8192);
    isBinaryOut = DiffEngine::isBinaryData(sample);
    if (isBinaryOut) {
        contentOut.clear();
        return true;
    }
    contentOut = file.readAll();
    return true;
}

QByteArray computeSha256(const QString &path, qint64 *sizeOut = nullptr, QString *errorOut = nullptr) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("DiffEngine", "Could not open '%1': %2")
                            .arg(path, file.errorString());
        }
        return {};
    }
    if (sizeOut) {
        *sizeOut = file.size();
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file)) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("DiffEngine", "Failed to read '%1' to compute SHA-256")
                            .arg(path);
        }
        return {};
    }
    return hash.result().toHex();
}

} // namespace

bool DiffEngine::isBinaryData(const QByteArray &sample) {
    if (sample.isEmpty()) {
        return false;
    }
    int controlCount = 0;
    for (unsigned char c : sample) {
        if (c == 0x00) {
            return true;
        }
        if (c < 0x09 || (c > 0x0D && c < 0x20 && c != 0x1B)) {
            ++controlCount;
        }
    }
    return (controlCount * 100 / sample.size()) > 25;
}

QString DiffEngine::decodeBytes(const QByteArray &data) {
    if (data.isEmpty()) {
        return {};
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString decoded = utf8(data);
    if (!utf8.hasError()) {
        return decoded;
    }
    return QString::fromLatin1(data);
#else
    QTextCodec *utf8 = QTextCodec::codecForName("UTF-8");
    if (utf8) {
        QTextCodec::ConverterState state;
        const QString decoded = utf8->toUnicode(data.constData(), data.size(), &state);
        if (state.invalidChars == 0) {
            return decoded;
        }
    }
    return QString::fromLatin1(data);
#endif
}

QStringList DiffEngine::splitLines(const QString &text) {
    if (text.isEmpty()) {
        return {};
    }
    QString normalized = text;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    QStringList lines = normalized.split(QLatin1Char('\n'));
    if (!lines.isEmpty() && lines.last().isEmpty()) {
        lines.removeLast();
    }
    return lines;
}

void DiffEngine::detectTextFormat(const QByteArray &rawBytes,
                                  bool &usesCrLfOut,
                                  bool &hasTrailingNewlineOut) {
    if (rawBytes.isEmpty()) {
        usesCrLfOut = false;
        hasTrailingNewlineOut = true;
        return;
    }
    usesCrLfOut = rawBytes.contains("\r\n");
    hasTrailingNewlineOut = rawBytes.endsWith('\n') || rawBytes.endsWith('\r');
}

QByteArray DiffEngine::encodeLines(const QStringList &lines,
                                   bool usesCrLf,
                                   bool hasTrailingNewline) {
    if (lines.isEmpty()) {
        return {};
    }
    const QString sep = usesCrLf ? QStringLiteral("\r\n") : QStringLiteral("\n");
    QString joined = lines.join(sep);
    if (hasTrailingNewline) {
        joined.append(sep);
    }
    return joined.toUtf8();
}

int DiffEngine::hunkIndexForRow(const FileDiffResult &diff, int row) {
    if (row < 0 || row >= diff.rows.size()) {
        return -1;
    }
    for (int i = 0; i < diff.hunks.size(); ++i) {
        const DiffHunk &h = diff.hunks[i];
        if (row >= h.startRow && row < h.startRow + h.rowCount) {
            return i;
        }
    }
    return -1;
}

QStringList DiffEngine::applyDiffRows(const FileDiffResult &diff,
                                      const QStringList &leftLines,
                                      const QStringList &rightLines,
                                      int startRow,
                                      int endRowInclusive,
                                      MergeDirection direction) {
    const QStringList &srcLines = (direction == MergeDirection::LeftToRight) ? leftLines : rightLines;
    QStringList targetLines = (direction == MergeDirection::LeftToRight) ? rightLines : leftLines;

    if (diff.rows.isEmpty()) {
        return targetLines;
    }

    const int clampedStart = std::max(0, std::min(startRow, endRowInclusive));
    const int clampedEnd = std::min(static_cast<int>(diff.rows.size()) - 1, std::max(startRow, endRowInclusive));
    if (clampedStart > clampedEnd) {
        return targetLines;
    }

    struct RowSlice {
        int r1 = 0;
        int r2 = 0;
    };
    QVector<RowSlice> slices;
    int r = clampedStart;
    while (r <= clampedEnd) {
        if (diff.rows[r].op == DiffOp::Equal) {
            ++r;
            continue;
        }
        const int sliceStart = r;
        while (r <= clampedEnd && diff.rows[r].op != DiffOp::Equal) {
            ++r;
        }
        slices.push_back({sliceStart, r - 1});
    }

    // Apply slices from bottom to top so earlier target line indices do not shift
    for (int s = slices.size() - 1; s >= 0; --s) {
        const int r1 = slices[s].r1;
        const int r2 = slices[s].r2;

        QStringList srcSlice;
        int firstTgtIdx = -1;
        int lastTgtIdx = -1;

        for (int rowIdx = r1; rowIdx <= r2; ++rowIdx) {
            const AlignedDiffRow &row = diff.rows[rowIdx];
            const int srcLineNum = (direction == MergeDirection::LeftToRight)
                                       ? row.leftLineNumber
                                       : row.rightLineNumber;
            const int tgtLineNum = (direction == MergeDirection::LeftToRight)
                                       ? row.rightLineNumber
                                       : row.leftLineNumber;

            if (srcLineNum >= 1 && srcLineNum <= srcLines.size()) {
                srcSlice.append(srcLines.at(srcLineNum - 1));
            }
            if (tgtLineNum >= 1 && tgtLineNum <= targetLines.size()) {
                if (firstTgtIdx < 0) {
                    firstTgtIdx = tgtLineNum - 1;
                }
                lastTgtIdx = tgtLineNum - 1;
            }
        }

        if (firstTgtIdx >= 0 && lastTgtIdx >= firstTgtIdx) {
            const int removeCount = lastTgtIdx - firstTgtIdx + 1;
            for (int k = 0; k < removeCount; ++k) {
                targetLines.removeAt(firstTgtIdx);
            }
            for (int k = 0; k < srcSlice.size(); ++k) {
                targetLines.insert(firstTgtIdx + k, srcSlice.at(k));
            }
        } else if (!srcSlice.isEmpty()) {
            int insertPos = 0;
            for (int prev = r1 - 1; prev >= 0; --prev) {
                const int prevTgt = (direction == MergeDirection::LeftToRight)
                                        ? diff.rows[prev].rightLineNumber
                                        : diff.rows[prev].leftLineNumber;
                if (prevTgt >= 1 && prevTgt <= targetLines.size()) {
                    insertPos = prevTgt; // 1-based line number == 0-based index immediately after it
                    break;
                }
            }
            for (int k = 0; k < srcSlice.size(); ++k) {
                targetLines.insert(insertPos + k, srcSlice.at(k));
            }
        }
    }

    return targetLines;
}

void DiffEngine::computeInlineSpans(const QString &leftLine,
                                    const QString &rightLine,
                                    QVector<InlineSpan> &leftSpans,
                                    QVector<InlineSpan> &rightSpans) {
    leftSpans.clear();
    rightSpans.clear();

    if (leftLine == rightLine) {
        return;
    }

    int prefix = 0;
    const int minLen = std::min(leftLine.size(), rightLine.size());
    while (prefix < minLen && leftLine.at(prefix) == rightLine.at(prefix)) {
        ++prefix;
    }

    int suffix = 0;
    while (suffix < (leftLine.size() - prefix) &&
           suffix < (rightLine.size() - prefix) &&
           leftLine.at(leftLine.size() - 1 - suffix) ==
               rightLine.at(rightLine.size() - 1 - suffix)) {
        ++suffix;
    }

    const int leftMidLen = leftLine.size() - prefix - suffix;
    const int rightMidLen = rightLine.size() - prefix - suffix;

    if (leftMidLen <= 0) {
        appendSpan(rightSpans, prefix, rightMidLen);
        return;
    }
    if (rightMidLen <= 0) {
        appendSpan(leftSpans, prefix, leftMidLen);
        return;
    }

    // Para subcadenas moderadas, aplicar Myers caracter a caracter; si son muy largas, resaltar el bloque completo
    if (leftMidLen + rightMidLen > 512) {
        appendSpan(leftSpans, prefix, leftMidLen);
        appendSpan(rightSpans, prefix, rightMidLen);
        return;
    }

    std::vector<QChar> a;
    std::vector<QChar> b;
    a.reserve(static_cast<size_t>(leftMidLen));
    b.reserve(static_cast<size_t>(rightMidLen));
    for (int i = 0; i < leftMidLen; ++i) {
        a.push_back(leftLine.at(prefix + i));
    }
    for (int j = 0; j < rightMidLen; ++j) {
        b.push_back(rightLine.at(prefix + j));
    }

    const auto edits = computeMyersEdits(
        a, b, [](QChar x, QChar y) { return x == y; }, 256);

    for (const RawEdit &e : edits) {
        if (e.kind == RawEditKind::Delete) {
            appendSpan(leftSpans, prefix + e.leftIndex, 1);
        } else if (e.kind == RawEditKind::Insert) {
            appendSpan(rightSpans, prefix + e.rightIndex, 1);
        }
    }
}

FileDiffResult DiffEngine::compareTextLines(const QStringList &leftLines,
                                            const QStringList &rightLines,
                                            const DiffOptions &options) {
    FileDiffResult result;
    result.leftExists = true;
    result.rightExists = true;
    result.isBinary = false;

    std::vector<QString> normLeft;
    std::vector<QString> normRight;
    normLeft.reserve(static_cast<size_t>(leftLines.size()));
    normRight.reserve(static_cast<size_t>(rightLines.size()));

    for (const QString &l : leftLines) {
        normLeft.push_back(normalizeLine(l, options));
    }
    for (const QString &r : rightLines) {
        normRight.push_back(normalizeLine(r, options));
    }

    const auto edits = computeMyersEdits(
        normLeft, normRight, [](const QString &x, const QString &y) { return x == y; });

    size_t idx = 0;
    while (idx < edits.size()) {
        if (edits[idx].kind == RawEditKind::Equal) {
            AlignedDiffRow row;
            row.op = DiffOp::Equal;
            row.leftLineNumber = edits[idx].leftIndex + 1;
            row.rightLineNumber = edits[idx].rightIndex + 1;
            row.leftText = leftLines.at(edits[idx].leftIndex);
            row.rightText = rightLines.at(edits[idx].rightIndex);
            result.rows.push_back(row);
            ++result.stats.equalLines;
            ++idx;
            continue;
        }

        // Agrupar Delete e Insert contiguos para alinearlos lado a lado
        const int hunkStart = result.rows.size();
        std::vector<int> deletedIndices;
        std::vector<int> insertedIndices;

        while (idx < edits.size() && edits[idx].kind != RawEditKind::Equal) {
            if (edits[idx].kind == RawEditKind::Delete) {
                deletedIndices.push_back(edits[idx].leftIndex);
            } else {
                insertedIndices.push_back(edits[idx].rightIndex);
            }
            ++idx;
        }

        const size_t pairCount = std::min(deletedIndices.size(), insertedIndices.size());
        const size_t maxCount = std::max(deletedIndices.size(), insertedIndices.size());

        for (size_t k = 0; k < maxCount; ++k) {
            AlignedDiffRow row;
            if (k < pairCount) {
                row.op = DiffOp::Replace;
                row.leftLineNumber = deletedIndices[k] + 1;
                row.rightLineNumber = insertedIndices[k] + 1;
                row.leftText = leftLines.at(deletedIndices[k]);
                row.rightText = rightLines.at(insertedIndices[k]);
                if (options.computeInlineDiff) {
                    computeInlineSpans(row.leftText,
                                       row.rightText,
                                       row.leftChangedSpans,
                                       row.rightChangedSpans);
                }
                ++result.stats.modifiedLines;
            } else if (k < deletedIndices.size()) {
                row.op = DiffOp::Delete;
                row.leftLineNumber = deletedIndices[k] + 1;
                row.rightLineNumber = -1;
                row.leftText = leftLines.at(deletedIndices[k]);
                ++result.stats.deletedLines;
            } else {
                row.op = DiffOp::Insert;
                row.leftLineNumber = -1;
                row.rightLineNumber = insertedIndices[k] + 1;
                row.rightText = rightLines.at(insertedIndices[k]);
                ++result.stats.addedLines;
            }
            result.rows.push_back(row);
        }

        if (result.rows.size() > hunkStart) {
            result.hunks.push_back({hunkStart, static_cast<int>(result.rows.size()) - hunkStart});
        }
    }

    result.identical = result.hunks.isEmpty();
    return result;
}

FileDiffResult DiffEngine::compareTexts(const QString &leftText,
                                        const QString &rightText,
                                        const DiffOptions &options) {
    return compareTextLines(splitLines(leftText), splitLines(rightText), options);
}

BinaryDiffInfo DiffEngine::compareBinaryFiles(const QString &leftPath,
                                                const QString &rightPath,
                                                QString *errorOut) {
    BinaryDiffInfo info;
    QFileInfo leftFi(leftPath);
    QFileInfo rightFi(rightPath);

    info.leftSize = leftFi.exists() ? leftFi.size() : 0;
    info.rightSize = rightFi.exists() ? rightFi.size() : 0;
    info.leftModified = leftFi.exists() ? leftFi.lastModified() : QDateTime();
    info.rightModified = rightFi.exists() ? rightFi.lastModified() : QDateTime();

    if (leftFi.exists()) {
        info.leftSha256 = computeSha256(leftPath, &info.leftSize, errorOut);
    }
    if (rightFi.exists()) {
        info.rightSha256 = computeSha256(rightPath, &info.rightSize, errorOut);
    }

    if (!leftFi.exists() || !rightFi.exists()) {
        info.identical = false;
        info.firstDiffOffset = 0;
        return info;
    }

    QFile fLeft(leftPath);
    QFile fRight(rightPath);
    if (!fLeft.open(QIODevice::ReadOnly) || !fRight.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("DiffEngine", "Could not open binary files for comparison.");
        }
        return info;
    }

    constexpr qint64 kChunkSize = 64 * 1024;
    constexpr int kSampleSize = 64;
    qint64 offset = 0;
    bool foundDiff = false;

    while (!fLeft.atEnd() || !fRight.atEnd()) {
        const QByteArray bLeft = fLeft.read(kChunkSize);
        const QByteArray bRight = fRight.read(kChunkSize);
        const int minSize = std::min(bLeft.size(), bRight.size());

        for (int i = 0; i < minSize; ++i) {
            if (bLeft.at(i) != bRight.at(i)) {
                info.firstDiffOffset = offset + i;
                foundDiff = true;
                break;
            }
        }
        if (!foundDiff && bLeft.size() != bRight.size()) {
            info.firstDiffOffset = offset + minSize;
            foundDiff = true;
        }
        if (foundDiff) {
            const qint64 sampleStart = std::max<qint64>(0, info.firstDiffOffset - 16);
            fLeft.seek(sampleStart);
            fRight.seek(sampleStart);
            info.leftSample = fLeft.read(kSampleSize);
            info.rightSample = fRight.read(kSampleSize);
            break;
        }
        offset += minSize;
    }

    info.identical = !foundDiff && (info.leftSize == info.rightSize);
    return info;
}

FileDiffResult DiffEngine::compareFiles(const QString &leftPath,
                                        const QString &rightPath,
                                        const DiffOptions &options) {
    FileDiffResult result;
    result.leftPath = leftPath;
    result.rightPath = rightPath;

    const QFileInfo leftFi(leftPath);
    const QFileInfo rightFi(rightPath);
    result.leftExists = !leftPath.isEmpty() && leftFi.exists() && leftFi.isFile();
    result.rightExists = !rightPath.isEmpty() && rightFi.exists() && rightFi.isFile();

    if (!result.leftExists && !result.rightExists) {
        result.errorMessage = QCoreApplication::translate("DiffEngine", "Neither file exists.");
        return result;
    }

    QByteArray leftData;
    QByteArray rightData;
    bool leftBin = false;
    bool rightBin = false;
    QString err;

    if (result.leftExists) {
        if (!readFileForDiff(leftPath, leftData, leftBin, err)) {
            result.errorMessage = err;
            return result;
        }
    }
    if (result.rightExists) {
        if (!readFileForDiff(rightPath, rightData, rightBin, err)) {
            result.errorMessage = err;
            return result;
        }
    }

    if (leftBin || rightBin) {
        result.isBinary = true;
        QString binErr;
        result.binaryInfo = compareBinaryFiles(
            result.leftExists ? leftPath : QString(),
            result.rightExists ? rightPath : QString(),
            &binErr);
        if (!binErr.isEmpty()) {
            result.errorMessage = binErr;
        }
        result.identical = result.binaryInfo.identical;
        return result;
    }

    const QStringList leftLines = result.leftExists ? splitLines(decodeBytes(leftData)) : QStringList{};
    const QStringList rightLines = result.rightExists ? splitLines(decodeBytes(rightData)) : QStringList{};

    FileDiffResult textDiff = compareTextLines(leftLines, rightLines, options);
    textDiff.leftPath = leftPath;
    textDiff.rightPath = rightPath;
    textDiff.leftExists = result.leftExists;
    textDiff.rightExists = result.rightExists;
    textDiff.identical = textDiff.identical && result.leftExists && result.rightExists;
    return textDiff;
}

QString DiffEngine::formatUnifiedDiff(const FileDiffResult &result,
                                      const QString &leftLabel,
                                      const QString &rightLabel,
                                      int contextLines) {
    if (result.isBinary) {
        return QCoreApplication::translate("DiffEngine", "Binary files differ (offset 0x%1)")
            .arg(result.binaryInfo.firstDiffOffset, 0, 16);
    }

    QString out;
    out += QStringLiteral("--- %1\n").arg(leftLabel.isEmpty() ? result.leftPath : leftLabel);
    out += QStringLiteral("+++ %1\n").arg(rightLabel.isEmpty() ? result.rightPath : rightLabel);

    if (result.hunks.isEmpty()) {
        out += QCoreApplication::translate("DiffEngine", "(No differences)\n");
        return out;
    }

    const int totalRows = result.rows.size();
    int hunkIdx = 0;
    while (hunkIdx < result.hunks.size()) {
        int start = std::max(0, result.hunks[hunkIdx].startRow - contextLines);
        int end = std::min(totalRows - 1,
                           result.hunks[hunkIdx].startRow + result.hunks[hunkIdx].rowCount - 1 + contextLines);

        // Fusionar hunks cercanos cuyo contexto se solape
        while (hunkIdx + 1 < result.hunks.size()) {
            const int nextStart = std::max(0, result.hunks[hunkIdx + 1].startRow - contextLines);
            if (nextStart <= end + 1) {
                ++hunkIdx;
                end = std::min(totalRows - 1,
                               result.hunks[hunkIdx].startRow + result.hunks[hunkIdx].rowCount - 1 + contextLines);
            } else {
                break;
            }
        }

        int leftStart = 0;
        int rightStart = 0;
        int leftCount = 0;
        int rightCount = 0;

        for (int r = start; r <= end; ++r) {
            const auto &row = result.rows[r];
            if (row.leftLineNumber > 0) {
                if (leftStart == 0) {
                    leftStart = row.leftLineNumber;
                }
                ++leftCount;
            }
            if (row.rightLineNumber > 0) {
                if (rightStart == 0) {
                    rightStart = row.rightLineNumber;
                }
                ++rightCount;
            }
        }

        out += QStringLiteral("@@ -%1,%2 +%3,%4 @@\n")
                   .arg(leftStart)
                   .arg(leftCount)
                   .arg(rightStart)
                   .arg(rightCount);

        for (int r = start; r <= end; ++r) {
            const auto &row = result.rows[r];
            switch (row.op) {
            case DiffOp::Equal:
                out += QLatin1Char(' ') + row.leftText + QLatin1Char('\n');
                break;
            case DiffOp::Delete:
                out += QLatin1Char('-') + row.leftText + QLatin1Char('\n');
                break;
            case DiffOp::Insert:
                out += QLatin1Char('+') + row.rightText + QLatin1Char('\n');
                break;
            case DiffOp::Replace:
                out += QLatin1Char('-') + row.leftText + QLatin1Char('\n');
                out += QLatin1Char('+') + row.rightText + QLatin1Char('\n');
                break;
            }
        }
        ++hunkIdx;
    }

    return out;
}

} // namespace comparito
