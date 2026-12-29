#pragma once

#include <QRegularExpression>
#include <QString>
#include <QVector>

namespace comparito {

class GitIgnoreMatcher {
public:
    GitIgnoreMatcher() = default;

    void addRulesFromText(const QString &gitIgnoreContent,
                          const QString &baseRelativeDir = QString());

    bool addRulesFromFile(const QString &gitIgnoreFilePath,
                          const QString &baseRelativeDir = QString());

    bool isEmpty() const { return m_rules.isEmpty(); }

    bool isIgnored(const QString &relativePath, bool isDirectory) const;

private:
    struct Rule {
        QString baseRelDir;
        bool isNegated = false;
        bool dirOnly = false;
        bool hasSlash = false;
        QRegularExpression regex;
    };

    static QRegularExpression compileGlob(const QString &pattern, bool hasSlash);

    QVector<Rule> m_rules;
};

} // namespace comparito
