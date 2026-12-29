#include "ui/SyntaxHighlighter.h"

#include <QApplication>
#include <QFileInfo>
#include <QFont>
#include <QPalette>
#include <QStringList>

namespace comparito {

SyntaxHighlighter::SyntaxHighlighter(QTextDocument *parent)
    : QSyntaxHighlighter(parent) {
    refreshPalette();
}

SyntaxLanguage SyntaxHighlighter::detectLanguage(const QString &filePathOrHint,
                                                 const QString &sampleContent) {
    const QFileInfo fi(filePathOrHint);
    const QString name = fi.fileName().toLower();
    const QString ext = fi.suffix().toLower();

    if (name == QLatin1String("cmakelists.txt") || ext == QLatin1String("cmake")) {
        return SyntaxLanguage::CMake;
    }
    if (ext == QLatin1String("c") || ext == QLatin1String("cc") || ext == QLatin1String("cpp") ||
        ext == QLatin1String("cxx") || ext == QLatin1String("h") || ext == QLatin1String("hh") ||
        ext == QLatin1String("hpp") || ext == QLatin1String("hxx") || ext == QLatin1String("java") ||
        ext == QLatin1String("cs")) {
        return SyntaxLanguage::Cpp;
    }
    if (ext == QLatin1String("py") || ext == QLatin1String("pyw")) {
        return SyntaxLanguage::Python;
    }
    if (ext == QLatin1String("js") || ext == QLatin1String("jsx") || ext == QLatin1String("ts") ||
        ext == QLatin1String("tsx") || ext == QLatin1String("mjs") || ext == QLatin1String("cjs")) {
        return SyntaxLanguage::JavaScript;
    }
    if (ext == QLatin1String("json") || ext == QLatin1String("geojson") ||
        ext == QLatin1String("webmanifest")) {
        return SyntaxLanguage::Json;
    }
    if (ext == QLatin1String("xml") || ext == QLatin1String("html") || ext == QLatin1String("htm") ||
        ext == QLatin1String("svg") || ext == QLatin1String("ui") || ext == QLatin1String("qrc") ||
        ext == QLatin1String("ts") || ext == QLatin1String("xhtml")) {
        return SyntaxLanguage::XmlHtml;
    }
    if (ext == QLatin1String("yml") || ext == QLatin1String("yaml") || ext == QLatin1String("toml") ||
        ext == QLatin1String("ini") || ext == QLatin1String("conf") || ext == QLatin1String("cfg") ||
        ext == QLatin1String("desktop")) {
        return SyntaxLanguage::YamlIni;
    }
    if (ext == QLatin1String("sh") || ext == QLatin1String("bash") || ext == QLatin1String("zsh") ||
        name == QLatin1String("dockerfile") || name == QLatin1String("makefile")) {
        return SyntaxLanguage::Bash;
    }
    if (ext == QLatin1String("sql")) {
        return SyntaxLanguage::Sql;
    }
    if (ext == QLatin1String("rs") || ext == QLatin1String("go")) {
        return SyntaxLanguage::RustGo;
    }

    const QString trimmed = sampleContent.trimmed();
    if (trimmed.startsWith(QLatin1Char('{')) || trimmed.startsWith(QLatin1Char('['))) {
        return SyntaxLanguage::Json;
    }
    if (trimmed.startsWith(QLatin1Char('<'))) {
        return SyntaxLanguage::XmlHtml;
    }
    if (trimmed.startsWith(QLatin1String("#!/bin/")) || trimmed.startsWith(QLatin1String("#!/usr/bin/env bash"))) {
        return SyntaxLanguage::Bash;
    }
    if (trimmed.startsWith(QLatin1String("#!/usr/bin/env python"))) {
        return SyntaxLanguage::Python;
    }

    return SyntaxLanguage::PlainText;
}

void SyntaxHighlighter::setLanguage(SyntaxLanguage language) {
    if (m_language == language) {
        return;
    }
    m_language = language;
    rebuildRules();
    rehighlight();
}

void SyntaxHighlighter::refreshPalette() {
    const bool isDark = QApplication::palette().color(QPalette::Base).lightness() < 128;

    m_keywordFmt = QTextCharFormat();
    m_keywordFmt.setFontWeight(QFont::Bold);
    m_keywordFmt.setForeground(isDark ? QColor(125, 185, 255) : QColor(0, 82, 180));

    m_typeFmt = QTextCharFormat();
    m_typeFmt.setForeground(isDark ? QColor(94, 218, 206) : QColor(0, 122, 135));

    m_stringFmt = QTextCharFormat();
    m_stringFmt.setForeground(isDark ? QColor(152, 224, 144) : QColor(24, 122, 46));

    m_numberFmt = QTextCharFormat();
    m_numberFmt.setForeground(isDark ? QColor(245, 174, 108) : QColor(178, 84, 0));

    m_commentFmt = QTextCharFormat();
    m_commentFmt.setFontItalic(true);
    m_commentFmt.setForeground(isDark ? QColor(142, 154, 170) : QColor(108, 118, 132));

    m_keyOrPreprocFmt = QTextCharFormat();
    m_keyOrPreprocFmt.setForeground(isDark ? QColor(214, 156, 255) : QColor(126, 34, 172));

    rebuildRules();
    rehighlight();
}

void SyntaxHighlighter::rebuildRules() {
    m_rules.clear();
    m_hasMultiLineComments = false;

    if (m_language == SyntaxLanguage::PlainText) {
        return;
    }

    auto addWordList = [this](const QStringList &words,
                              const QTextCharFormat &fmt,
                              QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption) {
        if (words.isEmpty()) {
            return;
        }
        const QString pattern = QStringLiteral("\\b(?:") + words.join(QLatin1Char('|')) + QStringLiteral(")\\b");
        m_rules.push_back({QRegularExpression(pattern, opts), fmt});
    };

    switch (m_language) {
    case SyntaxLanguage::Cpp:
        addWordList({QStringLiteral("alignas"), QStringLiteral("alignof"), QStringLiteral("auto"),
                     QStringLiteral("break"), QStringLiteral("case"), QStringLiteral("catch"),
                     QStringLiteral("class"), QStringLiteral("const"), QStringLiteral("constexpr"),
                     QStringLiteral("continue"), QStringLiteral("default"), QStringLiteral("delete"),
                     QStringLiteral("do"), QStringLiteral("else"), QStringLiteral("enum"),
                     QStringLiteral("explicit"), QStringLiteral("extern"), QStringLiteral("false"),
                     QStringLiteral("final"), QStringLiteral("for"), QStringLiteral("friend"),
                     QStringLiteral("if"), QStringLiteral("inline"), QStringLiteral("namespace"),
                     QStringLiteral("new"), QStringLiteral("noexcept"), QStringLiteral("nullptr"),
                     QStringLiteral("operator"), QStringLiteral("override"), QStringLiteral("private"),
                     QStringLiteral("protected"), QStringLiteral("public"), QStringLiteral("return"),
                     QStringLiteral("sizeof"), QStringLiteral("static"), QStringLiteral("static_cast"),
                     QStringLiteral("struct"), QStringLiteral("switch"), QStringLiteral("template"),
                     QStringLiteral("this"), QStringLiteral("throw"), QStringLiteral("true"),
                     QStringLiteral("try"), QStringLiteral("typedef"), QStringLiteral("typename"),
                     QStringLiteral("using"), QStringLiteral("virtual"), QStringLiteral("while")},
                    m_keywordFmt);
        addWordList({QStringLiteral("bool"), QStringLiteral("char"), QStringLiteral("double"),
                     QStringLiteral("float"), QStringLiteral("int"), QStringLiteral("long"),
                     QStringLiteral("qint64"), QStringLiteral("quint64"), QStringLiteral("short"),
                     QStringLiteral("size_t"), QStringLiteral("std"), QStringLiteral("uint8_t"),
                     QStringLiteral("uint16_t"), QStringLiteral("uint32_t"), QStringLiteral("uint64_t"),
                     QStringLiteral("unsigned"), QStringLiteral("void")},
                    m_typeFmt);
        m_rules.push_back({QRegularExpression(QStringLiteral("\\bQ[A-Z][A-Za-z0-9_]*\\b")), m_typeFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("^\\s*#[A-Za-z_]+.*")), m_keyOrPreprocFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\\b(?:0x[0-9A-Fa-f]+|\\d+(?:\\.\\d+)?)\\b")), m_numberFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("'(?:\\\\.|[^'\\\\])*'")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("//[^\n]*")), m_commentFmt});
        m_hasMultiLineComments = true;
        m_commentStartRx = QRegularExpression(QStringLiteral("/\\*"));
        m_commentEndRx = QRegularExpression(QStringLiteral("\\*/"));
        break;

    case SyntaxLanguage::Python:
        addWordList({QStringLiteral("and"), QStringLiteral("as"), QStringLiteral("assert"),
                     QStringLiteral("async"), QStringLiteral("await"), QStringLiteral("break"),
                     QStringLiteral("class"), QStringLiteral("continue"), QStringLiteral("def"),
                     QStringLiteral("del"), QStringLiteral("elif"), QStringLiteral("else"),
                     QStringLiteral("except"), QStringLiteral("False"), QStringLiteral("finally"),
                     QStringLiteral("for"), QStringLiteral("from"), QStringLiteral("global"),
                     QStringLiteral("if"), QStringLiteral("import"), QStringLiteral("in"),
                     QStringLiteral("is"), QStringLiteral("lambda"), QStringLiteral("None"),
                     QStringLiteral("nonlocal"), QStringLiteral("not"), QStringLiteral("or"),
                     QStringLiteral("pass"), QStringLiteral("raise"), QStringLiteral("return"),
                     QStringLiteral("self"), QStringLiteral("True"), QStringLiteral("try"),
                     QStringLiteral("while"), QStringLiteral("with"), QStringLiteral("yield")},
                    m_keywordFmt);
        m_rules.push_back({QRegularExpression(QStringLiteral("@[A-Za-z_][A-Za-z0-9_.]*")), m_keyOrPreprocFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\\b\\d+(?:\\.\\d+)?\\b")), m_numberFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("'(?:\\\\.|[^'\\\\])*'")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("#[^\n]*")), m_commentFmt});
        break;

    case SyntaxLanguage::JavaScript:
        addWordList({QStringLiteral("async"), QStringLiteral("await"), QStringLiteral("break"),
                     QStringLiteral("case"), QStringLiteral("catch"), QStringLiteral("class"),
                     QStringLiteral("const"), QStringLiteral("continue"), QStringLiteral("default"),
                     QStringLiteral("else"), QStringLiteral("export"), QStringLiteral("extends"),
                     QStringLiteral("false"), QStringLiteral("finally"), QStringLiteral("for"),
                     QStringLiteral("from"), QStringLiteral("function"), QStringLiteral("if"),
                     QStringLiteral("import"), QStringLiteral("in"), QStringLiteral("instanceof"),
                     QStringLiteral("interface"), QStringLiteral("let"), QStringLiteral("new"),
                     QStringLiteral("null"), QStringLiteral("of"), QStringLiteral("return"),
                     QStringLiteral("static"), QStringLiteral("switch"), QStringLiteral("this"),
                     QStringLiteral("throw"), QStringLiteral("true"), QStringLiteral("try"),
                     QStringLiteral("type"), QStringLiteral("typeof"), QStringLiteral("undefined"),
                     QStringLiteral("var"), QStringLiteral("while")},
                    m_keywordFmt);
        m_rules.push_back({QRegularExpression(QStringLiteral("\\b\\d+(?:\\.\\d+)?\\b")), m_numberFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("'(?:\\\\.|[^'\\\\])*'")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("`(?:\\\\.|[^`\\\\])*`")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("//[^\n]*")), m_commentFmt});
        m_hasMultiLineComments = true;
        m_commentStartRx = QRegularExpression(QStringLiteral("/\\*"));
        m_commentEndRx = QRegularExpression(QStringLiteral("\\*/"));
        break;

    case SyntaxLanguage::Json:
        m_rules.push_back({QRegularExpression(QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"(?=\\s*:)")), m_keyOrPreprocFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\\b(?:true|false|null)\\b")), m_keywordFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("-?\\b\\d+(?:\\.\\d+)?(?:[eE][+-]?\\d+)?\\b")), m_numberFmt});
        break;

    case SyntaxLanguage::XmlHtml:
        m_rules.push_back({QRegularExpression(QStringLiteral("</?[A-Za-z_:][A-Za-z0-9_.:-]*")), m_keywordFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("/?>")), m_keywordFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\\b[A-Za-z_:][A-Za-z0-9_.:-]*(?=\\s*=)")), m_keyOrPreprocFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\"(?:\\\\.|[^\"])*\"")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("'(?:\\\\.|[^'])*'")), m_stringFmt});
        m_hasMultiLineComments = true;
        m_commentStartRx = QRegularExpression(QStringLiteral("<!--"));
        m_commentEndRx = QRegularExpression(QStringLiteral("-->"));
        break;

    case SyntaxLanguage::YamlIni:
        m_rules.push_back({QRegularExpression(QStringLiteral("^\\s*\\[[^\\]]+\\]")), m_keywordFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("^\\s*[A-Za-z0-9_.-]+(?=\\s*[:=])")), m_keyOrPreprocFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\\b(?:true|false|yes|no|null|on|off)\\b"),
                                              QRegularExpression::CaseInsensitiveOption),
                           m_keywordFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\\b\\d+(?:\\.\\d+)?\\b")), m_numberFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("'(?:\\\\.|[^'\\\\])*'")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("(?:#|;)[^\n]*")), m_commentFmt});
        break;

    case SyntaxLanguage::Bash:
        addWordList({QStringLiteral("case"), QStringLiteral("do"), QStringLiteral("done"),
                     QStringLiteral("elif"), QStringLiteral("else"), QStringLiteral("esac"),
                     QStringLiteral("export"), QStringLiteral("fi"), QStringLiteral("for"),
                     QStringLiteral("function"), QStringLiteral("if"), QStringLiteral("in"),
                     QStringLiteral("local"), QStringLiteral("return"), QStringLiteral("set"),
                     QStringLiteral("then"), QStringLiteral("unset"), QStringLiteral("while")},
                    m_keywordFmt);
        m_rules.push_back({QRegularExpression(QStringLiteral("\\$\\{?[A-Za-z0-9_@#?*!]+\\}?")), m_keyOrPreprocFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("'[^']*'")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("#[^\n]*")), m_commentFmt});
        break;

    case SyntaxLanguage::Sql:
        addWordList({QStringLiteral("ALTER"), QStringLiteral("AND"), QStringLiteral("AS"),
                     QStringLiteral("ASC"), QStringLiteral("BY"), QStringLiteral("CASE"),
                     QStringLiteral("CREATE"), QStringLiteral("DELETE"), QStringLiteral("DESC"),
                     QStringLiteral("DISTINCT"), QStringLiteral("DROP"), QStringLiteral("ELSE"),
                     QStringLiteral("END"), QStringLiteral("FROM"), QStringLiteral("GROUP"),
                     QStringLiteral("HAVING"), QStringLiteral("IN"), QStringLiteral("INDEX"),
                     QStringLiteral("INNER"), QStringLiteral("INSERT"), QStringLiteral("INTO"),
                     QStringLiteral("IS"), QStringLiteral("JOIN"), QStringLiteral("LEFT"),
                     QStringLiteral("LIKE"), QStringLiteral("LIMIT"), QStringLiteral("NOT"),
                     QStringLiteral("NULL"), QStringLiteral("ON"), QStringLiteral("OR"),
                     QStringLiteral("ORDER"), QStringLiteral("OUTER"), QStringLiteral("PRIMARY"),
                     QStringLiteral("RIGHT"), QStringLiteral("SELECT"), QStringLiteral("SET"),
                     QStringLiteral("TABLE"), QStringLiteral("THEN"), QStringLiteral("UNION"),
                     QStringLiteral("UPDATE"), QStringLiteral("VALUES"), QStringLiteral("WHEN"),
                     QStringLiteral("WHERE")},
                    m_keywordFmt, QRegularExpression::CaseInsensitiveOption);
        m_rules.push_back({QRegularExpression(QStringLiteral("\\b\\d+(?:\\.\\d+)?\\b")), m_numberFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("'(?:''|[^'])*'")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("--[^\n]*")), m_commentFmt});
        m_hasMultiLineComments = true;
        m_commentStartRx = QRegularExpression(QStringLiteral("/\\*"));
        m_commentEndRx = QRegularExpression(QStringLiteral("\\*/"));
        break;

    case SyntaxLanguage::RustGo:
        addWordList({QStringLiteral("as"), QStringLiteral("async"), QStringLiteral("await"),
                     QStringLiteral("break"), QStringLiteral("chan"), QStringLiteral("const"),
                     QStringLiteral("continue"), QStringLiteral("crate"), QStringLiteral("defer"),
                     QStringLiteral("else"), QStringLiteral("enum"), QStringLiteral("extern"),
                     QStringLiteral("false"), QStringLiteral("fn"), QStringLiteral("for"),
                     QStringLiteral("func"), QStringLiteral("go"), QStringLiteral("if"),
                     QStringLiteral("impl"), QStringLiteral("import"), QStringLiteral("in"),
                     QStringLiteral("interface"), QStringLiteral("let"), QStringLiteral("loop"),
                     QStringLiteral("map"), QStringLiteral("match"), QStringLiteral("mod"),
                     QStringLiteral("mut"), QStringLiteral("package"), QStringLiteral("pub"),
                     QStringLiteral("range"), QStringLiteral("return"), QStringLiteral("select"),
                     QStringLiteral("self"), QStringLiteral("Self"), QStringLiteral("static"),
                     QStringLiteral("struct"), QStringLiteral("switch"), QStringLiteral("trait"),
                     QStringLiteral("true"), QStringLiteral("type"), QStringLiteral("unsafe"),
                     QStringLiteral("use"), QStringLiteral("var"), QStringLiteral("where"),
                     QStringLiteral("while")},
                    m_keywordFmt);
        addWordList({QStringLiteral("bool"), QStringLiteral("error"), QStringLiteral("f32"),
                     QStringLiteral("f64"), QStringLiteral("i8"), QStringLiteral("i16"),
                     QStringLiteral("i32"), QStringLiteral("i64"), QStringLiteral("int"),
                     QStringLiteral("isize"), QStringLiteral("Option"), QStringLiteral("Result"),
                     QStringLiteral("str"), QStringLiteral("string"), QStringLiteral("String"),
                     QStringLiteral("u8"), QStringLiteral("u16"), QStringLiteral("u32"),
                     QStringLiteral("u64"), QStringLiteral("uint"), QStringLiteral("usize"),
                     QStringLiteral("Vec")},
                    m_typeFmt);
        m_rules.push_back({QRegularExpression(QStringLiteral("\\b\\d+(?:\\.\\d+)?\\b")), m_numberFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("//[^\n]*")), m_commentFmt});
        m_hasMultiLineComments = true;
        m_commentStartRx = QRegularExpression(QStringLiteral("/\\*"));
        m_commentEndRx = QRegularExpression(QStringLiteral("\\*/"));
        break;

    case SyntaxLanguage::CMake:
        addWordList({QStringLiteral("add_custom_command"), QStringLiteral("add_custom_target"),
                     QStringLiteral("add_dependencies"), QStringLiteral("add_executable"),
                     QStringLiteral("add_library"), QStringLiteral("add_test"),
                     QStringLiteral("cmake_minimum_required"), QStringLiteral("else"),
                     QStringLiteral("elseif"), QStringLiteral("endif"), QStringLiteral("endforeach"),
                     QStringLiteral("endfunction"), QStringLiteral("file"), QStringLiteral("find_package"),
                     QStringLiteral("find_program"), QStringLiteral("foreach"), QStringLiteral("function"),
                     QStringLiteral("if"), QStringLiteral("include"), QStringLiteral("install"),
                     QStringLiteral("list"), QStringLiteral("message"), QStringLiteral("option"),
                     QStringLiteral("project"), QStringLiteral("set"),
                     QStringLiteral("target_compile_options"), QStringLiteral("target_include_directories"),
                     QStringLiteral("target_link_libraries")},
                    m_keywordFmt, QRegularExpression::CaseInsensitiveOption);
        m_rules.push_back({QRegularExpression(QStringLiteral("\\$\\{[A-Za-z0-9_]+\\}")), m_keyOrPreprocFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"")), m_stringFmt});
        m_rules.push_back({QRegularExpression(QStringLiteral("#[^\n]*")), m_commentFmt});
        break;

    case SyntaxLanguage::PlainText:
        break;
    }
}

void SyntaxHighlighter::highlightBlock(const QString &text) {
    if (m_language == SyntaxLanguage::PlainText || text.isEmpty()) {
        return;
    }

    for (const HighlightRule &rule : m_rules) {
        auto it = rule.pattern.globalMatch(text);
        while (it.hasNext()) {
            const auto match = it.next();
            setFormat(match.capturedStart(), match.capturedLength(), rule.format);
        }
    }

    if (!m_hasMultiLineComments) {
        return;
    }

    setCurrentBlockState(0);
    int startIndex = 0;
    if (previousBlockState() != 1) {
        const auto startMatch = m_commentStartRx.match(text);
        startIndex = startMatch.hasMatch() ? startMatch.capturedStart() : -1;
    }

    while (startIndex >= 0) {
        const auto endMatch = m_commentEndRx.match(text, startIndex);
        int commentLength = 0;
        if (!endMatch.hasMatch()) {
            setCurrentBlockState(1);
            commentLength = text.length() - startIndex;
        } else {
            commentLength = endMatch.capturedEnd() - startIndex;
        }
        setFormat(startIndex, commentLength, m_commentFmt);
        const auto nextStart = m_commentStartRx.match(text, startIndex + commentLength);
        startIndex = nextStart.hasMatch() ? nextStart.capturedStart() : -1;
    }
}

} // namespace comparito
