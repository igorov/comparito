#include "core/DiffEngine.h"
#include "core/FolderComparator.h"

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
};

QTEST_MAIN(TestComparitoCore)
#include "test_comparito_core.moc"
