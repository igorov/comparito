#pragma once

#include <QString>

namespace comparito {

enum class StructuralFormatMode {
    RawText = 0,
    AutoDetect = 1,
    JsonCanonical = 2,
    XmlCanonical = 3,
    CsvAligned = 4
};

struct StructuralFormatResult {
    QString formattedText;
    StructuralFormatMode appliedMode = StructuralFormatMode::RawText;
    bool transformed = false;
    QString warningMessage;
};

class StructuralFormatter {
public:
    static StructuralFormatMode detectMode(const QString &filePathOrHint,
                                           const QString &content);

    static StructuralFormatResult format(const QString &text,
                                         StructuralFormatMode mode,
                                         const QString &filePathOrHint = QString());

    static QString modeDisplayName(StructuralFormatMode mode);
};

} // namespace comparito
