#include "core/StructuralFormatter.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QStringList>
#include <QVector>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>

namespace comparito {

namespace {

int countUnquotedSeparator(const QString &line, QChar sep) {
    bool inQuotes = false;
    int count = 0;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line.at(i);
        if (c == QLatin1Char('"')) {
            if (inQuotes && i + 1 < line.size() && line.at(i + 1) == QLatin1Char('"')) {
                ++i;
            } else {
                inQuotes = !inQuotes;
            }
        } else if (!inQuotes && c == sep) {
            ++count;
        }
    }
    return count;
}

QChar detectCsvDelimiter(const QString &filePathOrHint, const QString &text) {
    const QString ext = QFileInfo(filePathOrHint).suffix().toLower();
    if (ext == QLatin1String("tsv")) {
        return QLatin1Char('\t');
    }

    const QStringList lines = text.split(QLatin1Char('\n'));
    const QChar candidates[] = {QLatin1Char(','), QLatin1Char(';'), QLatin1Char('\t')};
    QChar bestSep = QLatin1Char(',');
    int bestScore = 0;

    for (QChar sep : candidates) {
        int nonEmptyChecked = 0;
        int firstCount = -1;
        bool consistent = true;
        int totalSeps = 0;

        for (const QString &rawLine : lines) {
            const QString line = rawLine.trimmed();
            if (line.isEmpty()) {
                continue;
            }
            const int c = countUnquotedSeparator(line, sep);
            if (firstCount < 0) {
                firstCount = c;
            } else if (c != firstCount) {
                consistent = false;
            }
            totalSeps += c;
            ++nonEmptyChecked;
            if (nonEmptyChecked >= 12) {
                break;
            }
        }

        if (nonEmptyChecked >= 1 && firstCount >= 1) {
            const int score = totalSeps * (consistent ? 4 : 1);
            if (score > bestScore) {
                bestScore = score;
                bestSep = sep;
            }
        }
    }

    return bestSep;
}

QVector<QStringList> parseCsvRecords(const QString &text, QChar delimiter) {
    QVector<QStringList> rows;
    QStringList currentRow;
    QString currentField;
    bool inQuotes = false;

    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (inQuotes) {
            if (c == QLatin1Char('"')) {
                if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('"')) {
                    currentField.append(QLatin1Char('"'));
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else if (c == QLatin1Char('\r')) {
                continue;
            } else if (c == QLatin1Char('\n')) {
                currentField.append(QLatin1Char(' '));
            } else {
                currentField.append(c);
            }
        } else {
            if (c == QLatin1Char('"') && currentField.trimmed().isEmpty()) {
                currentField.clear();
                inQuotes = true;
            } else if (c == delimiter) {
                currentRow.append(currentField.trimmed());
                currentField.clear();
            } else if (c == QLatin1Char('\r')) {
                continue;
            } else if (c == QLatin1Char('\n')) {
                currentRow.append(currentField.trimmed());
                currentField.clear();
                const bool allEmpty = currentRow.size() == 1 && currentRow.first().isEmpty();
                if (!allEmpty) {
                    rows.push_back(currentRow);
                }
                currentRow.clear();
            } else {
                currentField.append(c);
            }
        }
    }

    if (!currentField.isEmpty() || !currentRow.isEmpty()) {
        currentRow.append(currentField.trimmed());
        const bool allEmpty = currentRow.size() == 1 && currentRow.first().isEmpty();
        if (!allEmpty) {
            rows.push_back(currentRow);
        }
    }

    return rows;
}

StructuralFormatResult formatJson(const QString &text) {
    StructuralFormatResult res;
    res.appliedMode = StructuralFormatMode::JsonCanonical;

    if (text.trimmed().isEmpty()) {
        res.formattedText = text;
        return res;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || doc.isNull()) {
        res.formattedText = text;
        res.warningMessage = QCoreApplication::translate(
                                 "StructuralFormatter",
                                 "Invalid JSON (offset %1): %2")
                                 .arg(err.offset)
                                 .arg(err.errorString());
        return res;
    }

    res.formattedText = QString::fromUtf8(doc.toJson(QJsonDocument::Indented));
    res.transformed = true;
    return res;
}

StructuralFormatResult formatXml(const QString &text) {
    StructuralFormatResult res;
    res.appliedMode = StructuralFormatMode::XmlCanonical;

    if (text.trimmed().isEmpty()) {
        res.formattedText = text;
        return res;
    }

    QXmlStreamReader reader(text);
    QString output;
    QXmlStreamWriter writer(&output);
    writer.setAutoFormatting(true);
    writer.setAutoFormattingIndent(2);

    while (!reader.atEnd()) {
        const auto token = reader.readNext();
        switch (token) {
        case QXmlStreamReader::StartDocument:
            writer.writeStartDocument(reader.documentVersion().toString(),
                                      reader.isStandaloneDocument());
            break;
        case QXmlStreamReader::EndDocument:
            writer.writeEndDocument();
            break;
        case QXmlStreamReader::StartElement: {
            const auto nsDecls = reader.namespaceDeclarations();
            for (const auto &ns : nsDecls) {
                writer.writeNamespace(ns.namespaceUri().toString(), ns.prefix().toString());
            }
            writer.writeStartElement(reader.qualifiedName().toString());
            QXmlStreamAttributes attrs = reader.attributes();
            std::sort(attrs.begin(), attrs.end(),
                      [](const QXmlStreamAttribute &a, const QXmlStreamAttribute &b) {
                          return a.qualifiedName().toString() < b.qualifiedName().toString();
                      });
            for (const auto &attr : attrs) {
                writer.writeAttribute(attr.qualifiedName().toString(), attr.value().toString());
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            writer.writeEndElement();
            break;
        case QXmlStreamReader::Characters:
            if (reader.isCDATA()) {
                writer.writeCDATA(reader.text().toString());
            } else if (!reader.isWhitespace()) {
                writer.writeCharacters(reader.text().toString().trimmed());
            }
            break;
        case QXmlStreamReader::Comment:
            writer.writeComment(reader.text().toString());
            break;
        case QXmlStreamReader::ProcessingInstruction:
            writer.writeProcessingInstruction(reader.processingInstructionTarget().toString(),
                                              reader.processingInstructionData().toString());
            break;
        case QXmlStreamReader::DTD:
            writer.writeDTD(reader.text().toString());
            break;
        default:
            break;
        }
    }

    if (reader.hasError()) {
        res.formattedText = text;
        res.warningMessage = QCoreApplication::translate(
                                 "StructuralFormatter",
                                 "Invalid XML (line %1): %2")
                                 .arg(reader.lineNumber())
                                 .arg(reader.errorString());
        return res;
    }

    res.formattedText = output;
    res.transformed = true;
    return res;
}

StructuralFormatResult formatCsv(const QString &text, const QString &filePathOrHint) {
    StructuralFormatResult res;
    res.appliedMode = StructuralFormatMode::CsvAligned;

    if (text.trimmed().isEmpty()) {
        res.formattedText = text;
        return res;
    }

    const QChar delim = detectCsvDelimiter(filePathOrHint, text);
    const QVector<QStringList> rows = parseCsvRecords(text, delim);
    if (rows.isEmpty()) {
        res.formattedText = text;
        return res;
    }

    int maxCols = 0;
    for (const QStringList &r : rows) {
        maxCols = std::max<int>(maxCols, r.size());
    }
    if (maxCols <= 0) {
        res.formattedText = text;
        return res;
    }

    QVector<int> widths(maxCols, 1);
    for (const QStringList &r : rows) {
        for (int c = 0; c < r.size(); ++c) {
            widths[c] = std::max<int>(widths[c], r.at(c).size());
        }
    }

    QStringList formattedLines;
    formattedLines.reserve(rows.size());
    for (const QStringList &r : rows) {
        QString line = QStringLiteral("| ");
        for (int c = 0; c < maxCols; ++c) {
            const QString val = (c < r.size()) ? r.at(c) : QString();
            line.append(val.leftJustified(widths[c], QLatin1Char(' ')));
            line.append((c + 1 < maxCols) ? QStringLiteral(" | ") : QStringLiteral(" |"));
        }
        formattedLines.append(line);
    }

    res.formattedText = formattedLines.join(QLatin1Char('\n')) + QLatin1Char('\n');
    res.transformed = true;
    return res;
}

} // namespace

StructuralFormatMode StructuralFormatter::detectMode(const QString &filePathOrHint,
                                                     const QString &content) {
    const QString lowerName = QFileInfo(filePathOrHint).fileName().toLower();
    const QString ext = QFileInfo(filePathOrHint).suffix().toLower();

    if (ext == QLatin1String("json") || ext == QLatin1String("geojson") ||
        ext == QLatin1String("webmanifest")) {
        return StructuralFormatMode::JsonCanonical;
    }
    if (ext == QLatin1String("xml") || ext == QLatin1String("svg") ||
        ext == QLatin1String("ui") || ext == QLatin1String("qrc") ||
        ext == QLatin1String("ts") || ext == QLatin1String("plist") ||
        ext == QLatin1String("xhtml") || lowerName.endsWith(QLatin1String(".metainfo.xml"))) {
        return StructuralFormatMode::XmlCanonical;
    }
    if (ext == QLatin1String("csv") || ext == QLatin1String("tsv")) {
        return StructuralFormatMode::CsvAligned;
    }

    const QString trimmed = content.trimmed();
    if ((trimmed.startsWith(QLatin1Char('{')) && trimmed.endsWith(QLatin1Char('}'))) ||
        (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']')))) {
        return StructuralFormatMode::JsonCanonical;
    }
    if (trimmed.startsWith(QLatin1String("<?xml")) ||
        (trimmed.startsWith(QLatin1Char('<')) && trimmed.endsWith(QLatin1Char('>')) &&
         !trimmed.startsWith(QLatin1String("<!DOCTYPE html"), Qt::CaseInsensitive))) {
        return StructuralFormatMode::XmlCanonical;
    }

    // Heuristic for pasted CSV/TSV in Scratchpad (>= 2 lines with consistent delimiter >= 2 cols)
    const QStringList lines = trimmed.split(QLatin1Char('\n'));
    if (lines.size() >= 2) {
        const QChar candidates[] = {QLatin1Char('\t'), QLatin1Char(','), QLatin1Char(';')};
        for (QChar sep : candidates) {
            const int c0 = countUnquotedSeparator(lines.at(0), sep);
            const int c1 = countUnquotedSeparator(lines.at(1), sep);
            if (c0 >= 2 && c0 == c1) {
                return StructuralFormatMode::CsvAligned;
            }
        }
    }

    return StructuralFormatMode::RawText;
}

StructuralFormatResult StructuralFormatter::format(const QString &text,
                                                   StructuralFormatMode mode,
                                                   const QString &filePathOrHint) {
    StructuralFormatMode targetMode = mode;
    if (targetMode == StructuralFormatMode::AutoDetect) {
        targetMode = detectMode(filePathOrHint, text);
    }

    switch (targetMode) {
    case StructuralFormatMode::JsonCanonical:
        return formatJson(text);
    case StructuralFormatMode::XmlCanonical:
        return formatXml(text);
    case StructuralFormatMode::CsvAligned:
        return formatCsv(text, filePathOrHint);
    case StructuralFormatMode::RawText:
    case StructuralFormatMode::AutoDetect:
        break;
    }

    StructuralFormatResult raw;
    raw.formattedText = text;
    raw.appliedMode = StructuralFormatMode::RawText;
    raw.transformed = false;
    return raw;
}

QString StructuralFormatter::modeDisplayName(StructuralFormatMode mode) {
    switch (mode) {
    case StructuralFormatMode::RawText:
        return QCoreApplication::translate("StructuralFormatter", "Raw text");
    case StructuralFormatMode::AutoDetect:
        return QCoreApplication::translate("StructuralFormatter", "Auto-Normalize (JSON/XML/CSV)");
    case StructuralFormatMode::JsonCanonical:
        return QCoreApplication::translate("StructuralFormatter", "JSON (sorted keys)");
    case StructuralFormatMode::XmlCanonical:
        return QCoreApplication::translate("StructuralFormatter", "XML (canonical)");
    case StructuralFormatMode::CsvAligned:
        return QCoreApplication::translate("StructuralFormatter", "CSV / TSV (aligned table)");
    }
    return {};
}

} // namespace comparito
