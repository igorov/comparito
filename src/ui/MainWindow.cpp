#include "ui/MainWindow.h"

#include "ui/DiffViewerWidget.h"
#include "ui/FileCompareWidget.h"
#include "ui/FolderCompareWidget.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QIcon>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>

namespace comparito {

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("Comparito"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("comparito"),
                                   QIcon(QStringLiteral(":/icons/comparito.svg"))));
    setMinimumSize(640, 480);
    resize(1100, 700);

    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);

    m_folderWidget = new FolderCompareWidget(this);
    m_fileWidget = new FileCompareWidget(this);

    const int folderIdx = m_tabs->addTab(
        m_folderWidget,
        QIcon::fromTheme(QStringLiteral("folder")),
        QStringLiteral("Carpetas"));
    const int fileIdx = m_tabs->addTab(
        m_fileWidget,
        QIcon::fromTheme(QStringLiteral("text-x-generic")),
        QStringLiteral("Archivos"));

    // Las dos pestañas principales no se cierran
    m_tabs->tabBar()->setTabButton(folderIdx, QTabBar::RightSide, nullptr);
    m_tabs->tabBar()->setTabButton(fileIdx, QTabBar::RightSide, nullptr);
    m_tabs->tabBar()->setTabButton(folderIdx, QTabBar::LeftSide, nullptr);
    m_tabs->tabBar()->setTabButton(fileIdx, QTabBar::LeftSide, nullptr);

    setCentralWidget(m_tabs);
    statusBar()->showMessage(QStringLiteral("Listo"));

    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::onCloseTab);
    connect(m_folderWidget, &FolderCompareWidget::openFileInNewTabRequested,
            this, &MainWindow::onOpenFileInNewTab);
    connect(m_folderWidget, &FolderCompareWidget::statusMessageRequested,
            statusBar(), [this](const QString &msg) { statusBar()->showMessage(msg); });

    setupMenusAndShortcuts();
    restoreWindowState();
}

MainWindow::~MainWindow() = default;

void MainWindow::setupMenusAndShortcuts() {
    QMenu *fileMenu = menuBar()->addMenu(QStringLiteral("&Archivo"));

    auto *folderTabAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("folder")),
                                             QStringLiteral("Comparar &carpetas"));
    folderTabAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+1")));
    connect(folderTabAct, &QAction::triggered, this, [this]() {
        m_tabs->setCurrentWidget(m_folderWidget);
    });

    auto *fileTabAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("text-x-generic")),
                                           QStringLiteral("Comparar &archivos"));
    fileTabAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+2")));
    connect(fileTabAct, &QAction::triggered, this, [this]() {
        m_tabs->setCurrentWidget(m_fileWidget);
    });

    fileMenu->addSeparator();

    auto *refreshAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("view-refresh")),
                                           QStringLiteral("&Recargar comparación"));
    refreshAct->setShortcut(QKeySequence::Refresh);
    connect(refreshAct, &QAction::triggered, this, &MainWindow::onRefreshCurrent);

    auto *closeTabAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("tab-close")),
                                            QStringLiteral("&Cerrar pestaña"));
    closeTabAct->setShortcut(QKeySequence::Close);
    connect(closeTabAct, &QAction::triggered, this, [this]() {
        onCloseTab(m_tabs->currentIndex());
    });

    fileMenu->addSeparator();

    auto *quitAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("application-exit")),
                                        QStringLiteral("&Salir"));
    quitAct->setShortcut(QKeySequence::Quit);
    connect(quitAct, &QAction::triggered, this, &QWidget::close);

    QMenu *navMenu = menuBar()->addMenu(QStringLiteral("&Navegar"));

    auto *nextDiffAct = navMenu->addAction(QIcon::fromTheme(QStringLiteral("go-down")),
                                           QStringLiteral("&Siguiente diferencia"));
    nextDiffAct->setShortcut(QKeySequence(Qt::Key_F7));
    connect(nextDiffAct, &QAction::triggered, this, &MainWindow::onNextDiff);

    auto *prevDiffAct = navMenu->addAction(QIcon::fromTheme(QStringLiteral("go-up")),
                                           QStringLiteral("Diferencia &anterior"));
    prevDiffAct->setShortcut(QKeySequence(QStringLiteral("Shift+F7")));
    connect(prevDiffAct, &QAction::triggered, this, &MainWindow::onPrevDiff);

    navMenu->addSeparator();

    auto *filterAct = navMenu->addAction(QIcon::fromTheme(QStringLiteral("edit-find")),
                                         QStringLiteral("&Filtrar árbol..."));
    filterAct->setShortcut(QKeySequence::Find);
    connect(filterAct, &QAction::triggered, this, &MainWindow::onFocusFilter);

    QMenu *helpMenu = menuBar()->addMenu(QStringLiteral("A&yuda"));
    auto *aboutAct = helpMenu->addAction(QIcon::fromTheme(QStringLiteral("help-about")),
                                         QStringLiteral("Acerca de &Comparito"));
    connect(aboutAct, &QAction::triggered, this, &MainWindow::onShowAbout);
}

void MainWindow::openFolderComparison(const QString &leftDir, const QString &rightDir) {
    m_tabs->setCurrentWidget(m_folderWidget);
    m_folderWidget->setPaths(leftDir, rightDir, true);
}

void MainWindow::openFileComparison(const QString &leftPath, const QString &rightPath) {
    m_tabs->setCurrentWidget(m_fileWidget);
    m_fileWidget->setFiles(leftPath, rightPath, true);
}

void MainWindow::onOpenFileInNewTab(const QString &leftPath,
                                    const QString &rightPath,
                                    const QString &title) {
    auto *viewer = new DiffViewerWidget(this);
    viewer->compareFiles(leftPath, rightPath);
    const int idx = m_tabs->addTab(viewer, QIcon::fromTheme(QStringLiteral("text-x-patch")), title);
    m_tabs->setCurrentIndex(idx);
}

void MainWindow::onCloseTab(int index) {
    if (index <= 1) {
        return; // Proteger las dos pestañas fijas
    }
    QWidget *w = m_tabs->widget(index);
    m_tabs->removeTab(index);
    if (w) {
        w->deleteLater();
    }
}

void MainWindow::onRefreshCurrent() {
    QWidget *current = m_tabs->currentWidget();
    if (current == m_folderWidget) {
        m_folderWidget->startComparison();
    } else if (current == m_fileWidget) {
        m_fileWidget->compareNow();
    } else if (auto *viewer = qobject_cast<DiffViewerWidget *>(current)) {
        viewer->reload();
    }
}

void MainWindow::onNextDiff() {
    QWidget *current = m_tabs->currentWidget();
    if (current == m_folderWidget) {
        m_folderWidget->navigateNextDiff();
    } else if (current == m_fileWidget) {
        m_fileWidget->navigateNextDiff();
    } else if (auto *viewer = qobject_cast<DiffViewerWidget *>(current)) {
        viewer->navigateNextDiff();
    }
}

void MainWindow::onPrevDiff() {
    QWidget *current = m_tabs->currentWidget();
    if (current == m_folderWidget) {
        m_folderWidget->navigatePreviousDiff();
    } else if (current == m_fileWidget) {
        m_fileWidget->navigatePreviousDiff();
    } else if (auto *viewer = qobject_cast<DiffViewerWidget *>(current)) {
        viewer->navigatePreviousDiff();
    }
}

void MainWindow::onFocusFilter() {
    m_tabs->setCurrentWidget(m_folderWidget);
    m_folderWidget->focusSearch();
}

void MainWindow::onShowAbout() {
    QMessageBox::about(
        this,
        QStringLiteral("Acerca de Comparito"),
        QStringLiteral("<h3>Comparito %1</h3>"
                       "<p>Aplicación nativa de escritorio para comparación de archivos y carpetas "
                       "en <b>C++20 + Qt 5.15 Widgets</b> (KDE Plasma 5 / Breeze).</p>"
                       "<p>Incluye motor de diferencias Myers con resaltado intra-línea, "
                       "comparación binaria con SHA-256 y exploración recursiva en segundo plano.</p>"
                       "<p><b>Autor:</b> Ernesto Igor Laura Mamani "
                       "(<a href=\"https://github.com/igorov\">Igorov</a>)<br/>"
                       "<b>Página oficial:</b> "
                       "<a href=\"https://igorov.github.io/comparito/\">https://igorov.github.io/comparito/</a><br/>"
                       "<b>Licencia:</b> GNU AGPL-3.0</p>")
            .arg(QApplication::applicationVersion()));
}

void MainWindow::restoreWindowState() {
    QSettings settings;
    const QByteArray geometry = settings.value(QStringLiteral("window/geometry")).toByteArray();
    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
    }
    const QByteArray splitterState = settings.value(QStringLiteral("folder/splitterState")).toByteArray();
    if (!splitterState.isEmpty() && m_folderWidget->mainSplitter()) {
        m_folderWidget->mainSplitter()->restoreState(splitterState);
    }
}

void MainWindow::saveWindowState() {
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    if (m_folderWidget->mainSplitter()) {
        settings.setValue(QStringLiteral("folder/splitterState"),
                          m_folderWidget->mainSplitter()->saveState());
    }
}

void MainWindow::closeEvent(QCloseEvent *event) {
    saveWindowState();
    QMainWindow::closeEvent(event);
}

} // namespace comparito
