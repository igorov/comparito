#pragma once

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

namespace comparito {

enum class SyntaxLanguage {
    PlainText = 0,
    Cpp,
    Python,
    JavaScript,
    Json,
    XmlHtml,
    YamlIni,
    Bash,
    Sql,
    RustGo,
    CMake
};

class SyntaxHighlighter : public QSyntaxHighlighter {
    Q_OBJECT

public:
    explicit SyntaxHighlighter(QTextDocument *parent = nullptr);

    static SyntaxLanguage detectLanguage(const QString &filePathOrHint,
                                         const QString &sampleContent = QString());

    void setLanguage(SyntaxLanguage language);
    SyntaxLanguage language() const { return m_language; }
    void refreshPalette();

protected:
    void highlightBlock(const QString &text) override;

private:
    struct HighlightRule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };

    void rebuildRules();

    SyntaxLanguage m_language = SyntaxLanguage::PlainText;
    QVector<HighlightRule> m_rules;

    bool m_hasMultiLineComments = false;
    QRegularExpression m_commentStartRx;
    QRegularExpression m_commentEndRx;

    QTextCharFormat m_keywordFmt;
    QTextCharFormat m_typeFmt;
    QTextCharFormat m_stringFmt;
    QTextCharFormat m_numberFmt;
    QTextCharFormat m_commentFmt;
    QTextCharFormat m_keyOrPreprocFmt;
};

} // namespace comparito
