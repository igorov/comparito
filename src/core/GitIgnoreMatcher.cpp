#include "core/GitIgnoreMatcher.h"

#include <QFile>
#include <QStringList>

namespace comparito {

QRegularExpression GitIgnoreMatcher::compileGlob(const QString &pattern, bool hasSlash) {
    QString rx;
    rx.reserve(pattern.size() * 2 + 12);
    rx.append(hasSlash ? QStringLiteral("^") : QStringLiteral("^(?:.+/)?"));

    const int n = pattern.size();
    int i = 0;
    while (i < n) {
        const QChar c = pattern.at(i);
        if (c == QLatin1Char('\\') && i + 1 < n) {
            rx.append(QRegularExpression::escape(QString(pattern.at(i + 1))));
            i += 2;
            continue;
        }
        if (c == QLatin1Char('*')) {
            if (i + 1 < n && pattern.at(i + 1) == QLatin1Char('*')) {
                if (i + 2 < n && pattern.at(i + 2) == QLatin1Char('/')) {
                    rx.append(QStringLiteral("(?:.+/)?"));
                    i += 3;
                    continue;
                }
                rx.append(QStringLiteral(".*"));
                i += 2;
                continue;
            }
            rx.append(QStringLiteral("[^/]*"));
            ++i;
            continue;
        }
        if (c == QLatin1Char('?')) {
            rx.append(QStringLiteral("[^/]"));
            ++i;
            continue;
        }
        if (c == QLatin1Char('[')) {
            const int closeIdx = pattern.indexOf(QLatin1Char(']'), i + 1);
            if (closeIdx > i + 1) {
                QString cls = pattern.mid(i + 1, closeIdx - i - 1);
                if (cls.startsWith(QLatin1Char('!'))) {
                    cls[0] = QLatin1Char('^');
                }
                rx.append(QLatin1Char('[') + cls + QLatin1Char(']'));
                i = closeIdx + 1;
                continue;
            }
        }
        rx.append(QRegularExpression::escape(QString(c)));
        ++i;
    }

    rx.append(QStringLiteral("$"));
    return QRegularExpression(rx);
}

void GitIgnoreMatcher::addRulesFromText(const QString &gitIgnoreContent,
                                        const QString &baseRelativeDir) {
    QString cleanBase = baseRelativeDir;
    while (cleanBase.startsWith(QLatin1Char('/'))) {
        cleanBase.remove(0, 1);
    }
    while (cleanBase.endsWith(QLatin1Char('/'))) {
        cleanBase.chop(1);
    }

    const QStringList lines = gitIgnoreContent.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }

        // Trim unescaped trailing spaces per gitignore spec
        while (line.endsWith(QLatin1Char(' ')) && !line.endsWith(QStringLiteral("\\ "))) {
            line.chop(1);
        }

        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }

        Rule rule;
        rule.baseRelDir = cleanBase;

        if (line.startsWith(QLatin1Char('!'))) {
            rule.isNegated = true;
            line.remove(0, 1);
        } else if (line.startsWith(QStringLiteral("\\#")) ||
                   line.startsWith(QStringLiteral("\\!"))) {
            line.remove(0, 1);
        }

        if (line.endsWith(QLatin1Char('/'))) {
            rule.dirOnly = true;
            while (line.endsWith(QLatin1Char('/'))) {
                line.chop(1);
            }
        }

        if (line.isEmpty()) {
            continue;
        }

        if (line.startsWith(QLatin1Char('/'))) {
            rule.hasSlash = true;
            while (line.startsWith(QLatin1Char('/'))) {
                line.remove(0, 1);
            }
        } else {
            rule.hasSlash = line.contains(QLatin1Char('/'));
        }

        if (line.isEmpty()) {
            continue;
        }

        rule.regex = compileGlob(line, rule.hasSlash);
        if (rule.regex.isValid()) {
            m_rules.push_back(std::move(rule));
        }
    }
}

bool GitIgnoreMatcher::addRulesFromFile(const QString &gitIgnoreFilePath,
                                        const QString &baseRelativeDir) {
    QFile f(gitIgnoreFilePath);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        return false;
    }
    addRulesFromText(QString::fromUtf8(f.readAll()), baseRelativeDir);
    return true;
}

bool GitIgnoreMatcher::isIgnored(const QString &relativePath, bool isDirectory) const {
    QString cleanRel = relativePath;
    while (cleanRel.startsWith(QLatin1Char('/'))) {
        cleanRel.remove(0, 1);
    }
    while (cleanRel.endsWith(QLatin1Char('/'))) {
        cleanRel.chop(1);
    }

    if (cleanRel == QLatin1String(".git") || cleanRel.endsWith(QLatin1String("/.git"))) {
        return true;
    }

    bool ignored = false;
    for (const Rule &rule : m_rules) {
        if (rule.dirOnly && !isDirectory) {
            continue;
        }

        QString candidate = cleanRel;
        if (!rule.baseRelDir.isEmpty()) {
            const QString prefix = rule.baseRelDir + QLatin1Char('/');
            if (!candidate.startsWith(prefix)) {
                continue;
            }
            candidate = candidate.mid(prefix.size());
        }

        if (rule.regex.match(candidate).hasMatch()) {
            ignored = !rule.isNegated;
        }
    }

    return ignored;
}

} // namespace comparito
