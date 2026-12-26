#include "ui/MainWindow.h"

#include <QApplication>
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

} // namespace

int main(int argc, char *argv[]) {
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);

    QApplication app(argc, argv);
#ifdef Q_OS_WIN
    if (QStyleFactory::keys().contains(QStringLiteral("Fusion"), Qt::CaseInsensitive)) {
        QApplication::setStyle(QStringLiteral("Fusion"));
    }
#endif
    QApplication::setApplicationName(QStringLiteral("comparito"));
    QApplication::setOrganizationName(QStringLiteral("comparito"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.2"));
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
                                    "Comparito — Native file and folder comparison tool (Qt 5 / Plasma 5)"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("left"),
                                 QCoreApplication::translate("main", "Left file or folder path."),
                                 QStringLiteral("[left]"));
    parser.addPositionalArgument(QStringLiteral("right"),
                                 QCoreApplication::translate("main", "Right file or folder path."),
                                 QStringLiteral("[right]"));
    parser.process(app);

    comparito::MainWindow window;

    const QStringList args = parser.positionalArguments();
    if (args.size() >= 2) {
        const QFileInfo leftFi(args.at(0));
        const QFileInfo rightFi(args.at(1));
        if (leftFi.isDir() && rightFi.isDir()) {
            window.openFolderComparison(leftFi.absoluteFilePath(), rightFi.absoluteFilePath());
        } else {
            window.openFileComparison(leftFi.absoluteFilePath(), rightFi.absoluteFilePath());
        }
    }

    window.show();
    return app.exec();
}
