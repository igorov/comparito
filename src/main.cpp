#include "ui/MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QIcon>
#ifdef Q_OS_WIN
#include <QStyleFactory>
#endif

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
    QApplication::setApplicationVersion(QStringLiteral("0.1.1"));
    QGuiApplication::setDesktopFileName(QStringLiteral("comparito"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("comparito"),
                                       QIcon(QStringLiteral(":/icons/comparito.svg"))));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Comparito — Comparador nativo de archivos y carpetas (Qt 5 / Plasma 5)"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("izquierda"),
                                 QStringLiteral("Ruta del archivo o carpeta izquierda."),
                                 QStringLiteral("[izquierda]"));
    parser.addPositionalArgument(QStringLiteral("derecha"),
                                 QStringLiteral("Ruta del archivo o carpeta derecha."),
                                 QStringLiteral("[derecha]"));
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
