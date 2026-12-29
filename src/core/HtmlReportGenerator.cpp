#include "core/HtmlReportGenerator.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QStringList>

#include <algorithm>

namespace comparito {

namespace {

QString commonReportCss() {
    return QStringLiteral(
        "  :root {\n"
        "    --bg: #f8fafc; --card: #ffffff; --text: #0f172a; --muted: #64748b; --border: #cbd5e1;\n"
        "    --add-bg: #dcfce7; --add-span: #86efac; --del-bg: #fee2e2; --del-span: #fca5a5;\n"
        "    --mod-l-bg: #fef3c7; --mod-l-span: #fcd34d; --mod-r-bg: #dbeafe; --mod-r-span: #93c5fd;\n"
        "    --gap-bg: #e2e8f0;\n"
        "  }\n"
        "  @media (prefers-color-scheme: dark) {\n"
        "    :root {\n"
        "      --bg: #0f172a; --card: #1e293b; --text: #e2e8f0; --muted: #94a3b8; --border: #334155;\n"
        "      --add-bg: #14532d88; --add-span: #166534; --del-bg: #7f1d1d88; --del-span: #991b1b;\n"
        "      --mod-l-bg: #78350f88; --mod-l-span: #92400e; --mod-r-bg: #1e3a8a88; --mod-r-span: #1d4ed8;\n"
        "      --gap-bg: #1e293b;\n"
        "    }\n"
        "  }\n"
        "  * { box-sizing: border-box; }\n"
        "  body { font-family: system-ui, -apple-system, sans-serif; background: var(--bg); color: var(--text); margin: 0; padding: 20px; }\n"
        "  .header { background: var(--card); border: 1px solid var(--border); border-radius: 10px; padding: 16px 20px; margin-bottom: 16px; }\n"
        "  h1 { font-size: 1.25rem; margin: 0 0 8px 0; }\n"
        "  .meta { font-size: 0.85rem; color: var(--muted); display: flex; flex-wrap: wrap; gap: 16px; }\n"
        "  .badges { display: flex; gap: 10px; margin-top: 12px; flex-wrap: wrap; }\n"
        "  .badge { font-size: 0.8rem; font-weight: 600; padding: 4px 10px; border-radius: 999px; border: 1px solid var(--border); }\n"
        "  table { width: 100%; border-collapse: collapse; background: var(--card); border: 1px solid var(--border); font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; font-size: 12.5px; }\n"
        "  th { text-align: left; padding: 8px 10px; border-bottom: 2px solid var(--border); background: var(--bg); font-family: system-ui, sans-serif; }\n"
        "  td { padding: 2px 8px; vertical-align: top; white-space: pre-wrap; word-break: break-all; border-bottom: 1px solid #8882; }\n"
        "  td.ln { width: 46px; text-align: right; color: var(--muted); user-select: none; border-right: 1px solid var(--border); white-space: nowrap; }\n"
        "  td.code { width: calc(50% - 46px); }\n"
        "  tr.add td.r { background: var(--add-bg); } tr.add td.l { background: var(--gap-bg); }\n"
        "  tr.del td.l { background: var(--del-bg); } tr.del td.r { background: var(--gap-bg); }\n"
        "  tr.mod td.l { background: var(--mod-l-bg); } tr.mod td.r { background: var(--mod-r-bg); }\n"
        "  mark.add { background: var(--add-span); color: inherit; border-radius: 2px; }\n"
        "  mark.del { background: var(--del-span); color: inherit; border-radius: 2px; }\n"
        "  mark.mod-l { background: var(--mod-l-span); color: inherit; border-radius: 2px; }\n"
        "  mark.mod-r { background: var(--mod-r-span); color: inherit; border-radius: 2px; }\n"
        "  footer { margin-top: 16px; font-size: 0.8rem; color: var(--muted); text-align: center; }\n");
}

QString renderLineWithSpans(const QString &text,
                            const QVector<InlineSpan> &spans,
                            const QString &markClass) {
    if (spans.isEmpty() || text.isEmpty()) {
        return text.toHtmlEscaped();
    }
    QString out;
    int pos = 0;
    for (const InlineSpan &s : spans) {
        if (s.start < pos || s.length <= 0 || s.start >= text.size()) {
            continue;
        }
        if (s.start > pos) {
            out += text.mid(pos, s.start - pos).toHtmlEscaped();
        }
        const int len = std::min<int>(s.length, text.size() - s.start);
        out += QStringLiteral("<mark class=\"%1\">%2</mark>")
                   .arg(markClass, text.mid(s.start, len).toHtmlEscaped());
        pos = s.start + len;
    }
    if (pos < text.size()) {
        out += text.mid(pos).toHtmlEscaped();
    }
    return out;
}

void appendFolderRowsHtml(const FolderEntry *node, int depth, QString &rowsHtml) {
    if (!node) {
        return;
    }
    for (const auto &chPtr : node->children) {
        const FolderEntry *e = chPtr.get();
        QString statusStr;
        QString rowClass;
        switch (e->status) {
        case CompareStatus::Identical:
            statusStr = QStringLiteral("=");
            break;
        case CompareStatus::Modified:
            statusStr = QStringLiteral("≠ Modified");
            rowClass = QStringLiteral("mod");
            break;
        case CompareStatus::LeftOnly:
            statusStr = QStringLiteral("← Left only");
            rowClass = QStringLiteral("del");
            break;
        case CompareStatus::RightOnly:
            statusStr = QStringLiteral("→ Right only");
            rowClass = QStringLiteral("add");
            break;
        case CompareStatus::TypeMismatch:
            statusStr = QStringLiteral("! Type mismatch");
            rowClass = QStringLiteral("mod");
            break;
        case CompareStatus::Error:
            statusStr = QStringLiteral("! Error");
            rowClass = QStringLiteral("del");
            break;
        }

        const QString indent = QString(depth * 2, QLatin1Char(' '));
        const QString prefix = (e->kind == EntryKind::Directory) ? QStringLiteral("[DIR] ") : QString();
        const QString leftCell = e->leftExists ? (indent + prefix + e->name).toHtmlEscaped() : QString();
        const QString rightCell = e->rightExists ? (indent + prefix + e->name).toHtmlEscaped() : QString();
        const QString lSize = (e->leftExists && e->kind == EntryKind::File) ? QString::number(e->leftSize) : QString();
        const QString rSize = (e->rightExists && e->kind == EntryKind::File) ? QString::number(e->rightSize) : QString();

        rowsHtml += QStringLiteral("<tr class=\"%1\"><td class=\"l code\">%2</td><td class=\"l ln\">%3</td>"
                                   "<td class=\"ln\" style=\"text-align:center;\">%4</td>"
                                   "<td class=\"r code\">%5</td><td class=\"r ln\">%6</td></tr>\n")
                        .arg(rowClass, leftCell, lSize, statusStr.toHtmlEscaped(), rightCell, rSize);

        if (e->kind == EntryKind::Directory) {
            appendFolderRowsHtml(e, depth + 1, rowsHtml);
        }
    }
}

} // namespace

QString HtmlReportGenerator::generateFileDiffHtml(const FileDiffResult &diff,
                                                  const QString &leftTitle,
                                                  const QString &rightTitle) {
    const QString lName = (leftTitle.isEmpty() ? diff.leftPath : leftTitle).toHtmlEscaped();
    const QString rName = (rightTitle.isEmpty() ? diff.rightPath : rightTitle).toHtmlEscaped();
    const QString now = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));

    QString html;
    html += QStringLiteral("<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"UTF-8\">\n"
                           "<title>Comparito Diff Report</title>\n<style>\n") +
            commonReportCss() +
            QStringLiteral("</style>\n</head>\n<body>\n");

    html += QStringLiteral("<div class=\"header\">\n"
                           "  <h1>Comparito — File Comparison Report</h1>\n"
                           "  <div class=\"meta\"><span>Generated: %1</span><span>Left: <b>%2</b></span><span>Right: <b>%3</b></span></div>\n")
                .arg(now, lName, rName);

    if (diff.isBinary) {
        html += QStringLiteral("  <div class=\"badges\"><span class=\"badge\">Binary comparison</span>"
                               "<span class=\"badge\">%1</span></div>\n</div>\n")
                    .arg(diff.identical ? QStringLiteral("Identical (SHA-256 match)")
                                        : QStringLiteral("Different (first byte diff at offset 0x%1)")
                                              .arg(diff.binaryInfo.firstDiffOffset, 0, 16));
        html += QStringLiteral("<table><tr><th>Property</th><th>Left</th><th>Right</th></tr>"
                               "<tr><td>Size (bytes)</td><td>%1</td><td>%2</td></tr>"
                               "<tr><td>SHA-256</td><td>%3</td><td>%4</td></tr></table>\n")
                    .arg(diff.binaryInfo.leftSize)
                    .arg(diff.binaryInfo.rightSize)
                    .arg(QString::fromLatin1(diff.binaryInfo.leftSha256).toHtmlEscaped(),
                         QString::fromLatin1(diff.binaryInfo.rightSha256).toHtmlEscaped());
    } else {
        html += QStringLiteral("  <div class=\"badges\">"
                               "<span class=\"badge\">+%1 added</span>"
                               "<span class=\"badge\">-%2 deleted</span>"
                               "<span class=\"badge\">~%3 modified</span>"
                               "<span class=\"badge\">=%4 equal</span>"
                               "<span class=\"badge\">%5 difference blocks</span>"
                               "</div>\n</div>\n")
                    .arg(diff.stats.addedLines)
                    .arg(diff.stats.deletedLines)
                    .arg(diff.stats.modifiedLines)
                    .arg(diff.stats.equalLines)
                    .arg(diff.hunks.size());

        html += QStringLiteral("<table>\n<thead><tr><th style=\"width:46px;\">#</th><th>%1</th>"
                               "<th style=\"width:46px;\">#</th><th>%2</th></tr></thead>\n<tbody>\n")
                    .arg(lName, rName);

        for (const AlignedDiffRow &row : diff.rows) {
            QString rowClass;
            QString lSpanClass;
            QString rSpanClass;
            switch (row.op) {
            case DiffOp::Equal:
                break;
            case DiffOp::Insert:
                rowClass = QStringLiteral("add");
                rSpanClass = QStringLiteral("add");
                break;
            case DiffOp::Delete:
                rowClass = QStringLiteral("del");
                lSpanClass = QStringLiteral("del");
                break;
            case DiffOp::Replace:
                rowClass = QStringLiteral("mod");
                lSpanClass = QStringLiteral("mod-l");
                rSpanClass = QStringLiteral("mod-r");
                break;
            }

            const QString lNum = (row.leftLineNumber > 0) ? QString::number(row.leftLineNumber) : QString();
            const QString rNum = (row.rightLineNumber > 0) ? QString::number(row.rightLineNumber) : QString();
            const QString lCode = renderLineWithSpans(row.leftText, row.leftChangedSpans, lSpanClass);
            const QString rCode = renderLineWithSpans(row.rightText, row.rightChangedSpans, rSpanClass);

            html += QStringLiteral("<tr class=\"%1\"><td class=\"l ln\">%2</td><td class=\"l code\">%3</td>"
                                   "<td class=\"r ln\">%4</td><td class=\"r code\">%5</td></tr>\n")
                        .arg(rowClass, lNum, lCode, rNum, rCode);
        }
        html += QStringLiteral("</tbody>\n</table>\n");
    }

    html += QStringLiteral("<footer>Generated by Comparito — https://igorov.github.io/comparito/</footer>\n"
                           "</body>\n</html>\n");
    return html;
}

QString HtmlReportGenerator::generateFolderDiffHtml(const FolderEntry *root,
                                                    const QString &leftRoot,
                                                    const QString &rightRoot) {
    const QString lName = leftRoot.toHtmlEscaped();
    const QString rName = rightRoot.toHtmlEscaped();
    const QString now = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));

    QString html;
    html += QStringLiteral("<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"UTF-8\">\n"
                           "<title>Comparito Folder Report</title>\n<style>\n") +
            commonReportCss() +
            QStringLiteral("</style>\n</head>\n<body>\n");

    const int mod = root ? root->modifiedCount : 0;
    const int lOnly = root ? root->leftOnlyCount : 0;
    const int rOnly = root ? root->rightOnlyCount : 0;
    const int eq = root ? root->identicalCount : 0;

    html += QStringLiteral("<div class=\"header\">\n"
                           "  <h1>Comparito — Folder Comparison Report</h1>\n"
                           "  <div class=\"meta\"><span>Generated: %1</span><span>Left: <b>%2</b></span><span>Right: <b>%3</b></span></div>\n"
                           "  <div class=\"badges\">"
                           "<span class=\"badge\">≠ %4 modified</span>"
                           "<span class=\"badge\">← %5 left only</span>"
                           "<span class=\"badge\">→ %6 right only</span>"
                           "<span class=\"badge\">= %7 identical</span>"
                           "</div>\n</div>\n")
                .arg(now, lName, rName)
                .arg(mod)
                .arg(lOnly)
                .arg(rOnly)
                .arg(eq);

    html += QStringLiteral("<table>\n<thead><tr><th>Left (%1)</th><th style=\"width:90px;\">Bytes</th>"
                           "<th style=\"width:120px;text-align:center;\">Status</th>"
                           "<th>Right (%2)</th><th style=\"width:90px;\">Bytes</th></tr></thead>\n<tbody>\n")
                .arg(lName, rName);

    QString rowsHtml;
    appendFolderRowsHtml(root, 0, rowsHtml);
    html += rowsHtml;

    html += QStringLiteral("</tbody>\n</table>\n"
                           "<footer>Generated by Comparito — https://igorov.github.io/comparito/</footer>\n"
                           "</body>\n</html>\n");
    return html;
}

} // namespace comparito
