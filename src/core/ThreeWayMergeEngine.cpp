#include "core/ThreeWayMergeEngine.h"

#include "core/DiffEngine.h"

#include <QCoreApplication>
#include <QFile>

#include <algorithm>

namespace comparito {

namespace {

struct SideEdit {
    int baseStart = 0; // 0-based inclusive in Base
    int baseEnd = 0;   // 0-based exclusive in Base (baseStart == baseEnd => pure insertion)
    QStringList replacementLines;
};

QVector<SideEdit> extractEditsAgainstBase(const QStringList &baseLines,
                                          const QStringList &sideLines,
                                          const DiffOptions &options) {
    DiffOptions cleanOpts = options;
    cleanOpts.computeInlineDiff = false;
    const FileDiffResult diff = DiffEngine::compareTextLines(baseLines, sideLines, cleanOpts);

    QVector<SideEdit> edits;
    int baseCursor = 0;
    int r = 0;
    while (r < diff.rows.size()) {
        if (diff.rows[r].op == DiffOp::Equal) {
            if (diff.rows[r].leftLineNumber >= 1) {
                baseCursor = diff.rows[r].leftLineNumber;
            }
            ++r;
            continue;
        }

        const int editBaseStart = baseCursor;
        int editBaseEnd = baseCursor;
        QStringList repl;

        while (r < diff.rows.size() && diff.rows[r].op != DiffOp::Equal) {
            const AlignedDiffRow &row = diff.rows[r];
            if (row.leftLineNumber >= 1) {
                editBaseEnd = row.leftLineNumber;
                baseCursor = row.leftLineNumber;
            }
            if (row.rightLineNumber >= 1 && row.rightLineNumber <= sideLines.size()) {
                repl.append(sideLines.at(row.rightLineNumber - 1));
            }
            ++r;
        }

        edits.push_back({editBaseStart, editBaseEnd, std::move(repl)});
    }

    return edits;
}

bool editsOverlap(const SideEdit &a, const SideEdit &b) {
    if (a.baseStart == a.baseEnd && b.baseStart == b.baseEnd) {
        return a.baseStart == b.baseStart;
    }
    if (a.baseStart == a.baseEnd) {
        return a.baseStart >= b.baseStart && a.baseStart <= b.baseEnd;
    }
    if (b.baseStart == b.baseEnd) {
        return b.baseStart >= a.baseStart && b.baseStart <= a.baseEnd;
    }
    return a.baseStart < b.baseEnd && b.baseStart < a.baseEnd;
}

QStringList reconstructSideForBaseWindow(const QStringList &baseLines,
                                         int winStart,
                                         int winEnd,
                                         const QVector<SideEdit> &edits,
                                         int firstEditIdx,
                                         int endEditIdx) {
    QStringList out;
    int cur = winStart;
    for (int i = firstEditIdx; i < endEditIdx; ++i) {
        const SideEdit &e = edits[i];
        while (cur < e.baseStart && cur < baseLines.size()) {
            out.append(baseLines.at(cur));
            ++cur;
        }
        out.append(e.replacementLines);
        cur = std::max(cur, e.baseEnd);
    }
    while (cur < winEnd && cur < baseLines.size()) {
        out.append(baseLines.at(cur));
        ++cur;
    }
    return out;
}

bool loadTextFileLines(const QString &path, QStringList &linesOut, QString *errorOut) {
    if (path.isEmpty()) {
        linesOut.clear();
        return true;
    }
    QFile f(path);
    if (!f.exists()) {
        linesOut.clear();
        return true;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ThreeWayMergeEngine",
                                                    "Could not open '%1': %2")
                            .arg(path, f.errorString());
        }
        return false;
    }
    linesOut = DiffEngine::splitLines(DiffEngine::decodeBytes(f.readAll()));
    return true;
}

} // namespace

QStringList MergeChunk::outputLines(bool insertConflictMarkers,
                                    const QString &localLabel,
                                    const QString &remoteLabel) const {
    switch (kind) {
    case MergeChunkKind::Unchanged:
        return baseLines;
    case MergeChunkKind::AutoLocal:
    case MergeChunkKind::AutoBothIdentical:
        return localLines;
    case MergeChunkKind::AutoRemote:
        return remoteLines;
    case MergeChunkKind::Conflict:
        switch (resolution) {
        case ConflictResolution::TakeLocal:
            return localLines;
        case ConflictResolution::TakeRemote:
            return remoteLines;
        case ConflictResolution::TakeBase:
            return baseLines;
        case ConflictResolution::TakeLocalThenRemote: {
            QStringList both = localLines;
            both.append(remoteLines);
            return both;
        }
        case ConflictResolution::TakeRemoteThenLocal: {
            QStringList both = remoteLines;
            both.append(localLines);
            return both;
        }
        case ConflictResolution::Unresolved:
            if (!insertConflictMarkers) {
                return localLines;
            }
            {
                QStringList marked;
                marked.append(QStringLiteral("<<<<<<< ") + localLabel);
                marked.append(localLines);
                marked.append(QStringLiteral("======="));
                marked.append(remoteLines);
                marked.append(QStringLiteral(">>>>>>> ") + remoteLabel);
                return marked;
            }
        }
    }
    return {};
}

int ThreeWayMergeResult::unresolvedConflictCount() const {
    int count = 0;
    for (const MergeChunk &c : chunks) {
        if (c.isConflict() && !c.isResolved()) {
            ++count;
        }
    }
    return count;
}

QStringList ThreeWayMergeResult::composeMergedLines(bool insertConflictMarkers,
                                                    const QString &localLabel,
                                                    const QString &remoteLabel) const {
    QStringList result;
    for (const MergeChunk &c : chunks) {
        result.append(c.outputLines(insertConflictMarkers, localLabel, remoteLabel));
    }
    return result;
}

ThreeWayMergeResult ThreeWayMergeEngine::mergeLines(const QStringList &baseLines,
                                                    const QStringList &localLines,
                                                    const QStringList &remoteLines,
                                                    const DiffOptions &options) {
    ThreeWayMergeResult res;

    const QVector<SideEdit> localEdits = extractEditsAgainstBase(baseLines, localLines, options);
    const QVector<SideEdit> remoteEdits = extractEditsAgainstBase(baseLines, remoteLines, options);

    int basePos = 0;
    int li = 0;
    int ri = 0;

    auto emitUnchangedUpTo = [&](int targetBasePos) {
        if (targetBasePos > basePos) {
            MergeChunk unchanged;
            unchanged.kind = MergeChunkKind::Unchanged;
            for (int k = basePos; k < targetBasePos && k < baseLines.size(); ++k) {
                unchanged.baseLines.append(baseLines.at(k));
            }
            unchanged.localLines = unchanged.baseLines;
            unchanged.remoteLines = unchanged.baseLines;
            res.chunks.push_back(std::move(unchanged));
            basePos = targetBasePos;
        }
    };

    while (li < localEdits.size() || ri < remoteEdits.size()) {
        const bool hasL = (li < localEdits.size());
        const bool hasR = (ri < remoteEdits.size());

        if (hasL && (!hasR || (!editsOverlap(localEdits[li], remoteEdits[ri]) &&
                               localEdits[li].baseEnd <= remoteEdits[ri].baseStart))) {
            const SideEdit &e = localEdits[li];
            emitUnchangedUpTo(e.baseStart);

            MergeChunk chunk;
            chunk.kind = MergeChunkKind::AutoLocal;
            for (int k = e.baseStart; k < e.baseEnd && k < baseLines.size(); ++k) {
                chunk.baseLines.append(baseLines.at(k));
            }
            chunk.localLines = e.replacementLines;
            chunk.remoteLines = chunk.baseLines;
            res.chunks.push_back(std::move(chunk));
            ++res.autoMergedCount;

            basePos = e.baseEnd;
            ++li;
            continue;
        }

        if (hasR && (!hasL || (!editsOverlap(localEdits[li], remoteEdits[ri]) &&
                               remoteEdits[ri].baseEnd <= localEdits[li].baseStart))) {
            const SideEdit &e = remoteEdits[ri];
            emitUnchangedUpTo(e.baseStart);

            MergeChunk chunk;
            chunk.kind = MergeChunkKind::AutoRemote;
            for (int k = e.baseStart; k < e.baseEnd && k < baseLines.size(); ++k) {
                chunk.baseLines.append(baseLines.at(k));
            }
            chunk.localLines = chunk.baseLines;
            chunk.remoteLines = e.replacementLines;
            res.chunks.push_back(std::move(chunk));
            ++res.autoMergedCount;

            basePos = e.baseEnd;
            ++ri;
            continue;
        }

        // Overlapping edits between Local and Remote: expand Base union window until clean boundary
        const int winStart = std::min(localEdits[li].baseStart, remoteEdits[ri].baseStart);
        int winEnd = std::max(localEdits[li].baseEnd, remoteEdits[ri].baseEnd);
        const int firstLi = li;
        const int firstRi = ri;
        ++li;
        ++ri;

        bool grew = true;
        while (grew) {
            grew = false;
            while (li < localEdits.size() &&
                   (localEdits[li].baseStart < winEnd ||
                    (localEdits[li].baseStart == winEnd && winStart == winEnd))) {
                winEnd = std::max(winEnd, localEdits[li].baseEnd);
                ++li;
                grew = true;
            }
            while (ri < remoteEdits.size() &&
                   (remoteEdits[ri].baseStart < winEnd ||
                    (remoteEdits[ri].baseStart == winEnd && winStart == winEnd))) {
                winEnd = std::max(winEnd, remoteEdits[ri].baseEnd);
                ++ri;
                grew = true;
            }
        }

        emitUnchangedUpTo(winStart);

        MergeChunk chunk;
        for (int k = winStart; k < winEnd && k < baseLines.size(); ++k) {
            chunk.baseLines.append(baseLines.at(k));
        }
        chunk.localLines = reconstructSideForBaseWindow(baseLines, winStart, winEnd, localEdits, firstLi, li);
        chunk.remoteLines = reconstructSideForBaseWindow(baseLines, winStart, winEnd, remoteEdits, firstRi, ri);

        if (chunk.localLines == chunk.remoteLines) {
            chunk.kind = MergeChunkKind::AutoBothIdentical;
            ++res.autoMergedCount;
        } else {
            chunk.kind = MergeChunkKind::Conflict;
            chunk.resolution = ConflictResolution::Unresolved;
            ++res.totalConflicts;
        }

        res.chunks.push_back(std::move(chunk));
        basePos = winEnd;
    }

    emitUnchangedUpTo(baseLines.size());
    return res;
}

ThreeWayMergeResult ThreeWayMergeEngine::mergeFiles(const QString &basePath,
                                                    const QString &localPath,
                                                    const QString &remotePath,
                                                    const DiffOptions &options,
                                                    QString *errorOut) {
    QStringList baseLines;
    QStringList localLines;
    QStringList remoteLines;

    if (!loadTextFileLines(basePath, baseLines, errorOut) ||
        !loadTextFileLines(localPath, localLines, errorOut) ||
        !loadTextFileLines(remotePath, remoteLines, errorOut)) {
        return {};
    }

    return mergeLines(baseLines, localLines, remoteLines, options);
}

} // namespace comparito
