#include "core/ArchiveSupport.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QIcon>
#include <QLocale>
#include <QSettings>
#include <QTranslator>
#ifdef Q_OS_WIN
#include <QStyleFactory>
#endif

namespace {

bool shouldLoadSpanish() {
    QSettings settings;
    const QString lang = settings.value(QStringLiteral("ui/language"), QStringLiteral("system")).toString();
    if (lang == QLatin1String("es")) {
        return true;
    }
    if (lang == QLatin1String("en")) {
        return false;
    }
    const QStringList uiLanguages = QLocale::system().uiLanguages();
    for (const QString &locale : uiLanguages) {
        if (locale.startsWith(QLatin1String("es"), Qt::CaseInsensitive)) {
            return true;
        }
        if (locale.startsWith(QLatin1String("en"), Qt::CaseInsensitive)) {
            return false;
        }
    }
    return false;
}

bool isFolderLike(const QString &path) {
    const QFileInfo fi(path);
    return fi.isDir() || comparito::ArchiveSupport::isSupportedArchivePath(path);
}

} // namespace

int main(int argc, char *argv[]) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif

    QApplication app(argc, argv);
#ifdef Q_OS_WIN
    if (QStyleFactory::keys().contains(QStringLiteral("Fusion"), Qt::CaseInsensitive)) {
        QApplication::setStyle(QStringLiteral("Fusion"));
    }
#endif
    QApplication::setApplicationName(QStringLiteral("comparito"));
    QApplication::setOrganizationName(QStringLiteral("comparito"));
    QApplication::setApplicationVersion(QStringLiteral(COMPARITO_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("comparito"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("comparito"),
                                       QIcon(QStringLiteral(":/icons/comparito.svg"))));

    QTranslator translator;
    if (shouldLoadSpanish()) {
        if (translator.load(QStringLiteral(":/i18n/comparito_es.qm"))) {
            app.installTranslator(&translator);
        }
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QCoreApplication::translate("main",
                                    "Comparito — Native file, folder, archive and image comparison & merge tool (Qt 5 / Qt 6)"));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption mergeOpt(
        QStringLiteral("merge"),
        QCoreApplication::translate("main", "Open 3-way merge mode: comparito --merge <local> <base> <remote> -o <merged>."));
    const QCommandLineOption outputOpt(
        QStringList{QStringLiteral("o"), QStringLiteral("output")},
        QCoreApplication::translate("main", "Output file path for 3-way merge."),
        QStringLiteral("file"));
    const QCommandLineOption scratchpadOpt(
        QStringLiteral("scratchpad"),
        QCoreApplication::translate("main", "Open a blank / clipboard text comparison tab."));
    const QCommandLineOption rememberLeftOpt(
        QStringLiteral("remember-left"),
        QCoreApplication::translate("main", "Store path as Left Side for later comparison (Dolphin menu helper)."),
        QStringLiteral("path"));
    const QCommandLineOption compareWithLeftOpt(
        QStringLiteral("compare-with-left"),
        QCoreApplication::translate("main", "Compare the previously remembered Left Side with <path>."),
        QStringLiteral("path"));

    parser.addOption(mergeOpt);
    parser.addOption(outputOpt);
    parser.addOption(scratchpadOpt);
    parser.addOption(rememberLeftOpt);
    parser.addOption(compareWithLeftOpt);

    parser.addPositionalArgument(QStringLiteral("paths"),
                                 QCoreApplication::translate("main", "Files/folders/archives to compare (or <local> <base> <remote> with --merge)."),
                                 QStringLiteral("[left right | local base remote]"));
    parser.process(app);

    if (parser.isSet(rememberLeftOpt)) {
        const QFileInfo fi(parser.value(rememberLeftOpt));
        QSettings settings;
        settings.setValue(QStringLiteral("dolphin/rememberedLeft"), fi.absoluteFilePath());
        return 0;
    }

    comparito::MainWindow window;
    const QStringList args = parser.positionalArguments();

    if (parser.isSet(compareWithLeftOpt)) {
        QSettings settings;
        const QString left = settings.value(QStringLiteral("dolphin/rememberedLeft")).toString();
        const QString right = QFileInfo(parser.value(compareWithLeftOpt)).absoluteFilePath();
        if (!left.isEmpty()) {
            if (isFolderLike(left) || isFolderLike(right)) {
                window.openFolderComparison(left, right);
            } else {
                window.openFileComparison(left, right);
            }
        }
    } else if (parser.isSet(mergeOpt)) {
        const QString local = args.value(0);
        const QString base = args.value(1);
        const QString remote = args.value(2);
        const QString outPath = parser.value(outputOpt);
        window.setMergeExitMode(!outPath.isEmpty());
        window.openThreeWayMerge(local, base, remote, outPath);
    } else if (parser.isSet(scratchpadOpt)) {
        window.openScratchpad();
    } else if (args.size() >= 2) {
        const QFileInfo leftFi(args.at(0));
        const QFileInfo rightFi(args.at(1));
        if (isFolderLike(leftFi.absoluteFilePath()) || isFolderLike(rightFi.absoluteFilePath())) {
            window.openFolderComparison(leftFi.absoluteFilePath(), rightFi.absoluteFilePath());
        } else {
            window.openFileComparison(leftFi.absoluteFilePath(), rightFi.absoluteFilePath());
        }
    }

    window.show();
    const int exitCode = app.exec();
    if (parser.isSet(mergeOpt) && !parser.value(outputOpt).isEmpty()) {
        return window.lastMergeSaved() ? 0 : 1;
    }
    return exitCode;
}
