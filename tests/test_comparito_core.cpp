#include "core/ArchiveSupport.h"
#include "core/DiffEngine.h"
#include "core/FolderComparator.h"
#include "core/FolderSyncPlanner.h"
#include "core/GitIgnoreMatcher.h"
#include "core/HtmlReportGenerator.h"
#include "core/StructuralFormatter.h"
#include "core/ThreeWayMergeEngine.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace comparito;

namespace {

void writeTextFile(const QString &path, const QByteArray &data) {
    QFileInfo fi(path);
    QDir().mkpath(fi.absolutePath());
    QFile f(path);
    QVERIFY2(f.open(QIODevice::WriteOnly), qPrintable(path));
    f.write(data);
    f.close();
}

} // namespace

class TestComparitoCore : public QObject {
    Q_OBJECT

private slots:
    void testMyersIdenticalAndEmpty() {
        const FileDiffResult emptyRes = DiffEngine::compareTexts(QString(), QString());
        QVERIFY(emptyRes.identical);
        QCOMPARE(emptyRes.hunks.size(), 0);
        QCOMPARE(emptyRes.rows.size(), 0);

        const QString text = QStringLiteral("uno\ndos\ntres\n");
        const FileDiffResult sameRes = DiffEngine::compareTexts(text, text);
        QVERIFY(sameRes.identical);
        QCOMPARE(sameRes.stats.equalLines, 3);
        QCOMPARE(sameRes.stats.addedLines, 0);
        QCOMPARE(sameRes.stats.deletedLines, 0);
        QCOMPARE(sameRes.stats.modifiedLines, 0);
    }

    void testMyersInsertDeleteReplace() {
        const QString left = QStringLiteral("a\nb\nc\nd\n");
        const QString right = QStringLiteral("a\nB\nc\ne\nf\n");
        const FileDiffResult res = DiffEngine::compareTexts(left, right);

        QVERIFY(!res.identical);
        QCOMPARE(res.stats.equalLines, 2);
        QCOMPARE(res.stats.modifiedLines, 2);
        QCOMPARE(res.stats.addedLines, 1);
        QCOMPARE(res.hunks.size(), 2);
    }

    void testInlineCharacterSpans() {
        QVector<InlineSpan> leftSpans;
        QVector<InlineSpan> rightSpans;
        DiffEngine::computeInlineSpans(
            QStringLiteral("int valor = 10;"),
            QStringLiteral("int valor = 20;"),
            leftSpans,
            rightSpans);

        QCOMPARE(leftSpans.size(), 1);
        QCOMPARE(rightSpans.size(), 1);
        QCOMPARE(QStringLiteral("int valor = 10;").mid(leftSpans[0].start, leftSpans[0].length),
                 QStringLiteral("1"));
        QCOMPARE(QStringLiteral("int valor = 20;").mid(rightSpans[0].start, rightSpans[0].length),
                 QStringLiteral("2"));
    }

    void testWhitespaceIgnore() {
        const QString left = QStringLiteral("hola mundo\n");
        const QString right = QStringLiteral("hola   mundo  \n");

        DiffOptions strictOpts;
        strictOpts.ignoreAllWhitespace = false;
        const FileDiffResult strictRes = DiffEngine::compareTexts(left, right, strictOpts);
        QVERIFY(!strictRes.identical);

        DiffOptions ignoreOpts;
        ignoreOpts.ignoreAllWhitespace = true;
        const FileDiffResult ignoreRes = DiffEngine::compareTexts(left, right, ignoreOpts);
        QVERIFY(ignoreRes.identical);
    }

    void testBinaryDiffDetection() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString pathA = dir.filePath(QStringLiteral("a.bin"));
        const QString pathB = dir.filePath(QStringLiteral("b.bin"));

        QByteArray dataA("\x00\x01\x02\x03\x04\x05\x06\x07", 8);
        QByteArray dataB("\x00\x01\x02\x99\x04\x05\x06\x07", 8);
        writeTextFile(pathA, dataA);
        writeTextFile(pathB, dataB);

        const FileDiffResult res = DiffEngine::compareFiles(pathA, pathB);
        QVERIFY(res.isBinary);
        QVERIFY(!res.identical);
        QCOMPARE(res.binaryInfo.firstDiffOffset, qint64(3));
        QVERIFY(!res.binaryInfo.leftSha256.isEmpty());
        QVERIFY(!res.binaryInfo.rightSha256.isEmpty());
        QVERIFY(res.binaryInfo.leftSha256 != res.binaryInfo.rightSha256);
    }

    void testFolderComparisonTree() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString leftRoot = dir.filePath(QStringLiteral("left"));
        const QString rightRoot = dir.filePath(QStringLiteral("right"));

        writeTextFile(leftRoot + QStringLiteral("/same.txt"), "igual\n");
        writeTextFile(rightRoot + QStringLiteral("/same.txt"), "igual\n");

        writeTextFile(leftRoot + QStringLiteral("/sub/mod.txt"), "version 1\n");
        writeTextFile(rightRoot + QStringLiteral("/sub/mod.txt"), "version 2\n");

        writeTextFile(leftRoot + QStringLiteral("/only_left.txt"), "izq\n");
        writeTextFile(rightRoot + QStringLiteral("/only_right.txt"), "der\n");

        // Carpeta ignorada por defecto
        writeTextFile(leftRoot + QStringLiteral("/.git/config"), "a\n");
        writeTextFile(rightRoot + QStringLiteral("/.git/config"), "b\n");

        FolderComparator comparator;
        FolderCompareOptions opts;
        const FolderCompareResult res = comparator.compare(leftRoot, rightRoot, opts);

        QVERIFY(res.errorMessage.isEmpty());
        QVERIFY(res.root != nullptr);
        QCOMPARE(res.root->identicalCount, 1);
        QCOMPARE(res.root->modifiedCount, 1);
        QCOMPARE(res.root->leftOnlyCount, 1);
        QCOMPARE(res.root->rightOnlyCount, 1);
        QCOMPARE(res.root->totalDiffCount(), 3);
    }

    void testApplyDiffRowsSingleLineAndHunk() {
        // Multi-line replace hunk: transfer ONLY the middle differing line
        const QStringList left = {
            QStringLiteral("header"),
            QStringLiteral("left_1"),
            QStringLiteral("left_2"),
            QStringLiteral("left_3"),
            QStringLiteral("footer")
        };
        const QStringList right = {
            QStringLiteral("header"),
            QStringLiteral("right_1"),
            QStringLiteral("right_2"),
            QStringLiteral("right_3"),
            QStringLiteral("footer")
        };

        const FileDiffResult diff = DiffEngine::compareTextLines(left, right);
        QCOMPARE(diff.hunks.size(), 1);
        QCOMPARE(diff.hunks[0].startRow, 1);
        QCOMPARE(diff.hunks[0].rowCount, 3);
        QCOMPARE(DiffEngine::hunkIndexForRow(diff, 0), -1);
        QCOMPARE(DiffEngine::hunkIndexForRow(diff, 2), 0);

        // Transfer only row 2 (left_2 -> right_2), leaving right_1 and right_3 intact
        const QStringList updatedRight = DiffEngine::applyDiffRows(
            diff, left, right, 2, 2, MergeDirection::LeftToRight);
        const QStringList expectedRight = {
            QStringLiteral("header"),
            QStringLiteral("right_1"),
            QStringLiteral("left_2"),
            QStringLiteral("right_3"),
            QStringLiteral("footer")
        };
        QCOMPARE(updatedRight, expectedRight);

        // Transfer entire hunk Right -> Left
        const QStringList updatedLeft = DiffEngine::applyDiffRows(
            diff, left, right, 1, 3, MergeDirection::RightToLeft);
        QCOMPARE(updatedLeft, right);
    }

    void testApplyDiffRowsInsertIntoFillerAndDelete() {
        // Pure insertion of 3 lines on Left (Right has alignment fillers)
        const QStringList left = {
            QStringLiteral("start"),
            QStringLiteral("ins_A"),
            QStringLiteral("ins_B"),
            QStringLiteral("ins_C"),
            QStringLiteral("end")
        };
        const QStringList right = {
            QStringLiteral("start"),
            QStringLiteral("end")
        };

        const FileDiffResult diff = DiffEngine::compareTextLines(left, right);
        QCOMPARE(diff.rows.size(), 5);

        // Pick ONLY the middle inserted line (row 2 = "ins_B") and copy Left -> Right
        const QStringList rightWithMiddle = DiffEngine::applyDiffRows(
            diff, left, right, 2, 2, MergeDirection::LeftToRight);
        const QStringList expectedMiddle = {
            QStringLiteral("start"),
            QStringLiteral("ins_B"),
            QStringLiteral("end")
        };
        QCOMPARE(rightWithMiddle, expectedMiddle);

        // Copy Right (empty filler at row 2) -> Left: deletes ONLY "ins_B" from Left!
        const QStringList leftWithoutMiddle = DiffEngine::applyDiffRows(
            diff, left, right, 2, 2, MergeDirection::RightToLeft);
        const QStringList expectedWithoutMiddle = {
            QStringLiteral("start"),
            QStringLiteral("ins_A"),
            QStringLiteral("ins_C"),
            QStringLiteral("end")
        };
        QCOMPARE(leftWithoutMiddle, expectedWithoutMiddle);
    }

    void testDetectAndEncodeLineEndings() {
        bool crlf = false;
        bool trailing = false;
        DiffEngine::detectTextFormat(QByteArray("a\r\nb\r\n"), crlf, trailing);
        QVERIFY(crlf);
        QVERIFY(trailing);
        QCOMPARE(DiffEngine::encodeLines({QStringLiteral("a"), QStringLiteral("b")}, crlf, trailing),
                 QByteArray("a\r\nb\r\n"));

        DiffEngine::detectTextFormat(QByteArray("x\ny"), crlf, trailing);
        QVERIFY(!crlf);
        QVERIFY(!trailing);
        QCOMPARE(DiffEngine::encodeLines({QStringLiteral("x"), QStringLiteral("y")}, crlf, trailing),
                 QByteArray("x\ny"));
    }

    void testStructuralFormatterJsonXmlCsv() {
        // JSON with different formatting and key order should become identical when canonicalized
        const QString j1 = QStringLiteral("{\"b\":2,\"a\":1}");
        const QString j2 = QStringLiteral("{\n  \"a\": 1,\n  \"b\": 2\n}\n");
        const auto f1 = StructuralFormatter::format(j1, StructuralFormatMode::AutoDetect);
        const auto f2 = StructuralFormatter::format(j2, StructuralFormatMode::AutoDetect);
        QCOMPARE(f1.appliedMode, StructuralFormatMode::JsonCanonical);
        QVERIFY(f1.transformed);
        QVERIFY(f1.warningMessage.isEmpty());
        QCOMPARE(f1.formattedText, f2.formattedText);

        // XML with attributes in different order
        const QString x1 = QStringLiteral("<item z=\"1\" a=\"2\">hi</item>");
        const QString x2 = QStringLiteral("<item a=\"2\" z=\"1\">\n  hi\n</item>");
        const auto fx1 = StructuralFormatter::format(x1, StructuralFormatMode::XmlCanonical);
        const auto fx2 = StructuralFormatter::format(x2, StructuralFormatMode::XmlCanonical);
        QVERIFY(fx1.transformed && fx2.transformed);
        QCOMPARE(fx1.formattedText, fx2.formattedText);

        // CSV alignment
        const QString csv = QStringLiteral("name,age\nAna,30\nRoberto,7\n");
        const auto fcsv = StructuralFormatter::format(csv, StructuralFormatMode::CsvAligned, QStringLiteral("a.csv"));
        QVERIFY(fcsv.transformed);
        QVERIFY(fcsv.formattedText.contains(QStringLiteral("| Roberto | 7   |")));
    }

    void testGitIgnoreMatcher() {
        GitIgnoreMatcher m;
        m.addRulesFromText(QStringLiteral(
            "# comment\n"
            "*.log\n"
            "!important.log\n"
            "dist/\n"
            "/rootonly.txt\n"));

        QVERIFY(m.isIgnored(QStringLiteral("debug.log"), false));
        QVERIFY(m.isIgnored(QStringLiteral("sub/debug.log"), false));
        QVERIFY(!m.isIgnored(QStringLiteral("important.log"), false));
        QVERIFY(m.isIgnored(QStringLiteral("dist"), true));
        QVERIFY(!m.isIgnored(QStringLiteral("dist"), false));
        QVERIFY(m.isIgnored(QStringLiteral("rootonly.txt"), false));
        QVERIFY(!m.isIgnored(QStringLiteral("sub/rootonly.txt"), false));

        // Nested rules
        m.addRulesFromText(QStringLiteral("*.tmp\n"), QStringLiteral("src"));
        QVERIFY(m.isIgnored(QStringLiteral("src/cache.tmp"), false));
        QVERIFY(!m.isIgnored(QStringLiteral("other/cache.tmp"), false));
    }

    void testArchiveSupportDeflateAndZipSlip() {
        // Test raw DEFLATE round-trip via qCompress
        const QByteArray payload = QByteArray("Comparito archive test payload! ").repeated(20);
        const QByteArray zlib = qCompress(payload);
        const QByteArray rawDeflate = ArchiveSupport::rawDeflateFromZlib(zlib);
        QByteArray inflated;
        QString err;
        QVERIFY2(ArchiveSupport::inflateRawDeflate(rawDeflate, inflated, &err), qPrintable(err));
        QCOMPARE(inflated, payload);

        // Build a minimal valid ZIP with one stored file and verify extraction
        auto putLe16 = [](QByteArray &b, quint16 v) {
            b.append(static_cast<char>(v & 0xFF));
            b.append(static_cast<char>((v >> 8) & 0xFF));
        };
        auto putLe32 = [](QByteArray &b, quint32 v) {
            b.append(static_cast<char>(v & 0xFF));
            b.append(static_cast<char>((v >> 8) & 0xFF));
            b.append(static_cast<char>((v >> 16) & 0xFF));
            b.append(static_cast<char>((v >> 24) & 0xFF));
        };

        auto makeZip = [&](const QByteArray &name, const QByteArray &data) {
            QByteArray zip;
            // Local file header
            putLe32(zip, 0x04034B50U);
            putLe16(zip, 20); putLe16(zip, 0); putLe16(zip, 0);
            putLe16(zip, 0); putLe16(zip, 0); putLe32(zip, 0);
            putLe32(zip, static_cast<quint32>(data.size()));
            putLe32(zip, static_cast<quint32>(data.size()));
            putLe16(zip, static_cast<quint16>(name.size()));
            putLe16(zip, 0);
            zip.append(name);
            zip.append(data);

            const quint32 cdOffset = static_cast<quint32>(zip.size());
            // Central directory header
            putLe32(zip, 0x02014B50U);
            putLe16(zip, 20); putLe16(zip, 20); putLe16(zip, 0); putLe16(zip, 0);
            putLe16(zip, 0); putLe16(zip, 0); putLe32(zip, 0);
            putLe32(zip, static_cast<quint32>(data.size()));
            putLe32(zip, static_cast<quint32>(data.size()));
            putLe16(zip, static_cast<quint16>(name.size()));
            putLe16(zip, 0); putLe16(zip, 0); putLe16(zip, 0); putLe16(zip, 0);
            putLe32(zip, 0); putLe32(zip, 0);
            zip.append(name);

            const quint32 cdSize = static_cast<quint32>(zip.size()) - cdOffset;
            // End of central directory
            putLe32(zip, 0x06054B50U);
            putLe16(zip, 0); putLe16(zip, 0);
            putLe16(zip, 1); putLe16(zip, 1);
            putLe32(zip, cdSize); putLe32(zip, cdOffset);
            putLe16(zip, 0);
            return zip;
        };

        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString goodZip = dir.filePath(QStringLiteral("ok.zip"));
        writeTextFile(goodZip, makeZip("sub/hello.txt", "hola zip"));
        const QString outDir = dir.filePath(QStringLiteral("out"));
        QVERIFY2(ArchiveSupport::extractArchiveToDir(goodZip, outDir, &err), qPrintable(err));
        QFile extracted(outDir + QStringLiteral("/sub/hello.txt"));
        QVERIFY(extracted.open(QIODevice::ReadOnly));
        QCOMPARE(extracted.readAll(), QByteArray("hola zip"));

        // Zip-Slip path traversal must be rejected
        const QString evilZip = dir.filePath(QStringLiteral("evil.zip"));
        writeTextFile(evilZip, makeZip("../escape.txt", "nope"));
        QString evilErr;
        QVERIFY(!ArchiveSupport::extractArchiveToDir(evilZip, outDir, &evilErr));
        QVERIFY(!evilErr.isEmpty());
    }

    void testFolderSyncPlanner() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString leftRoot = dir.filePath(QStringLiteral("L"));
        const QString rightRoot = dir.filePath(QStringLiteral("R"));

        writeTextFile(leftRoot + QStringLiteral("/onlyL.txt"), "L");
        writeTextFile(rightRoot + QStringLiteral("/onlyR.txt"), "R");
        writeTextFile(leftRoot + QStringLiteral("/mod.txt"), "v2");
        writeTextFile(rightRoot + QStringLiteral("/mod.txt"), "v1");

        FolderComparator cmp;
        const FolderCompareResult cmpRes = cmp.compare(leftRoot, rightRoot);
        QVERIFY(cmpRes.root != nullptr);

        const auto plan = FolderSyncPlanner::buildPlan(
            cmpRes.root.get(), leftRoot, rightRoot,
            FolderSyncMode::MirrorLeftToRight, /*deleteOrphans=*/true);
        QCOMPARE(plan.size(), 3);

        const SyncExecutionResult exec = FolderSyncPlanner::executePlan(plan);
        QCOMPARE(exec.errors.size(), 0);
        QCOMPARE(exec.copiedCount, 2);
        QCOMPARE(exec.deletedCount, 1);
        QVERIFY(QFile::exists(rightRoot + QStringLiteral("/onlyL.txt")));
        QVERIFY(!QFile::exists(rightRoot + QStringLiteral("/onlyR.txt")));
    }

    void testThreeWayMergeEngine() {
        const QStringList base = {
            QStringLiteral("line1"),
            QStringLiteral("line2"),
            QStringLiteral("line3"),
            QStringLiteral("line4")
        };
        // Local changes line1; Remote changes line4 => clean auto-merge
        const QStringList localClean = {
            QStringLiteral("LOCAL1"),
            QStringLiteral("line2"),
            QStringLiteral("line3"),
            QStringLiteral("line4")
        };
        const QStringList remoteClean = {
            QStringLiteral("line1"),
            QStringLiteral("line2"),
            QStringLiteral("line3"),
            QStringLiteral("REMOTE4")
        };
        auto cleanRes = ThreeWayMergeEngine::mergeLines(base, localClean, remoteClean);
        QCOMPARE(cleanRes.totalConflicts, 0);
        QCOMPARE(cleanRes.autoMergedCount, 2);
        const QStringList expectedClean = {
            QStringLiteral("LOCAL1"),
            QStringLiteral("line2"),
            QStringLiteral("line3"),
            QStringLiteral("REMOTE4")
        };
        QCOMPARE(cleanRes.composeMergedLines(), expectedClean);

        // Both change line2 differently => 1 conflict
        const QStringList localConf = {
            QStringLiteral("line1"), QStringLiteral("L2"), QStringLiteral("line3"), QStringLiteral("line4")
        };
        const QStringList remoteConf = {
            QStringLiteral("line1"), QStringLiteral("R2"), QStringLiteral("line3"), QStringLiteral("line4")
        };
        auto confRes = ThreeWayMergeEngine::mergeLines(base, localConf, remoteConf);
        QCOMPARE(confRes.totalConflicts, 1);
        QCOMPARE(confRes.unresolvedConflictCount(), 1);
        QVERIFY(confRes.composeMergedLines().join(QLatin1Char('\n')).contains(QStringLiteral("<<<<<<<")));

        for (MergeChunk &c : confRes.chunks) {
            if (c.isConflict()) {
                c.resolution = ConflictResolution::TakeLocalThenRemote;
            }
        }
        QCOMPARE(confRes.unresolvedConflictCount(), 0);
        const QStringList expectedBoth = {
            QStringLiteral("line1"), QStringLiteral("L2"), QStringLiteral("R2"),
            QStringLiteral("line3"), QStringLiteral("line4")
        };
        QCOMPARE(confRes.composeMergedLines(), expectedBoth);
    }

    void testHtmlReportGenerator() {
        const FileDiffResult diff = DiffEngine::compareTexts(
            QStringLiteral("<a>1</a>\nsame\n"),
            QStringLiteral("<a>2</a>\nsame\n"));
        const QString html = HtmlReportGenerator::generateFileDiffHtml(diff, QStringLiteral("L.xml"), QStringLiteral("R.xml"));
        QVERIFY(html.contains(QStringLiteral("<!DOCTYPE html>")));
        QVERIFY(html.contains(QStringLiteral("&lt;a&gt;")));
        QVERIFY(html.contains(QStringLiteral("<mark class=\"mod-l\">1</mark>")));
        QVERIFY(html.contains(QStringLiteral("<mark class=\"mod-r\">2</mark>")));

        FolderEntry root;
        root.kind = EntryKind::Directory;
        root.name = QStringLiteral("/");
        auto child = std::make_unique<FolderEntry>();
        child->name = QStringLiteral("a.txt");
        child->leftExists = true;
        child->rightExists = true;
        child->status = CompareStatus::Modified;
        root.children.push_back(std::move(child));
        root.modifiedCount = 1;
        const QString folderHtml = HtmlReportGenerator::generateFolderDiffHtml(&root, QStringLiteral("/L"), QStringLiteral("/R"));
        QVERIFY(folderHtml.contains(QStringLiteral("a.txt")));
        QVERIFY(folderHtml.contains(QStringLiteral("Modified")));
    }
};

QTEST_MAIN(TestComparitoCore)
#include "test_comparito_core.moc"
