#include "ui/MainWindow.h"

#include "core/ArchiveSupport.h"
#include "ui/DiffViewerWidget.h"
#include "ui/FileCompareWidget.h"
#include "ui/FolderCompareWidget.h"
#include "ui/ThreeWayMergeWidget.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace comparito {

namespace {
constexpr int kMaxRecentPairs = 12;
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("Comparito"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("comparito"),
                                   QIcon(QStringLiteral(":/icons/comparito.svg"))));
    setMinimumSize(720, 500);
    resize(1180, 740);
    setAcceptDrops(true);

    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);

    m_folderWidget = new FolderCompareWidget(this);
    m_fileWidget = new FileCompareWidget(this);

    const int folderIdx = m_tabs->addTab(
        m_folderWidget,
        QIcon::fromTheme(QStringLiteral("folder")),
        tr("Folders"));
    const int fileIdx = m_tabs->addTab(
        m_fileWidget,
        QIcon::fromTheme(QStringLiteral("text-x-generic")),
        tr("Files"));

    // Protect the two main tabs from being closed
    m_tabs->tabBar()->setTabButton(folderIdx, QTabBar::RightSide, nullptr);
    m_tabs->tabBar()->setTabButton(fileIdx, QTabBar::RightSide, nullptr);
    m_tabs->tabBar()->setTabButton(folderIdx, QTabBar::LeftSide, nullptr);
    m_tabs->tabBar()->setTabButton(fileIdx, QTabBar::LeftSide, nullptr);

    setCentralWidget(m_tabs);
    statusBar()->showMessage(tr("Ready"));

    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::onCloseTab);
    connect(m_folderWidget, &FolderCompareWidget::openFileInNewTabRequested,
            this, &MainWindow::onOpenFileInNewTab);
    connect(m_folderWidget, &FolderCompareWidget::statusMessageRequested,
            statusBar(), [this](const QString &msg) { statusBar()->showMessage(msg); });
    connect(m_folderWidget, &FolderCompareWidget::comparisonStarted,
            this, [this](const QString &l, const QString &r) {
                recordRecentPair(QStringLiteral("folder"), l, r);
            });
    connect(m_fileWidget, &FileCompareWidget::comparisonStarted,
            this, [this](const QString &l, const QString &r) {
                recordRecentPair(QStringLiteral("file"), l, r);
            });

    setupTabCornerButtons();
    setupMenusAndShortcuts();
    restoreWindowState();
}

MainWindow::~MainWindow() = default;

void MainWindow::setupTabCornerButtons() {
    auto *corner = new QWidget(m_tabs);
    auto *layout = new QHBoxLayout(corner);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->setSpacing(4);

    auto *scratchBtn = new QToolButton(corner);
    scratchBtn->setIcon(QIcon::fromTheme(QStringLiteral("edit-paste")));
    scratchBtn->setText(tr("+ Scratchpad"));
    scratchBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    scratchBtn->setAutoRaise(true);
    scratchBtn->setToolTip(tr("New blank / clipboard text comparison (Ctrl+N)"));
    connect(scratchBtn, &QToolButton::clicked, this, [this]() { openScratchpad(); });

    auto *mergeBtn = new QToolButton(corner);
    mergeBtn->setIcon(QIcon::fromTheme(QStringLiteral("vcs-merge"),
                                       QIcon::fromTheme(QStringLiteral("document-edit"))));
    mergeBtn->setText(tr("+ 3-Way Merge"));
    mergeBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    mergeBtn->setAutoRaise(true);
    mergeBtn->setToolTip(tr("Open a new 3-way merge tab (Ctrl+M)"));
    connect(mergeBtn, &QToolButton::clicked, this, [this]() { openThreeWayMerge(); });

    layout->addWidget(scratchBtn);
    layout->addWidget(mergeBtn);
    m_tabs->setCornerWidget(corner, Qt::TopRightCorner);
}

void MainWindow::setupMenusAndShortcuts() {
    QMenu *fileMenu = menuBar()->addMenu(tr("&File"));

    auto *folderTabAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("folder")),
                                             tr("Compare &folders"));
    folderTabAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+1")));
    connect(folderTabAct, &QAction::triggered, this, [this]() {
        m_tabs->setCurrentWidget(m_folderWidget);
    });

    auto *fileTabAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("text-x-generic")),
                                           tr("Compare f&iles"));
    fileTabAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+2")));
    connect(fileTabAct, &QAction::triggered, this, [this]() {
        m_tabs->setCurrentWidget(m_fileWidget);
    });

    fileMenu->addSeparator();

    auto *newScratchAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("edit-paste")),
                                              tr("&New Text / Clipboard Comparison"));
    newScratchAct->setShortcut(QKeySequence::New);
    connect(newScratchAct, &QAction::triggered, this, [this]() { openScratchpad(); });

    auto *newMergeAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("vcs-merge"),
                                                             QIcon::fromTheme(QStringLiteral("document-edit"))),
                                            tr("New &3-Way Merge..."));
    newMergeAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+M")));
    connect(newMergeAct, &QAction::triggered, this, [this]() { openThreeWayMerge(); });

    m_recentMenu = fileMenu->addMenu(QIcon::fromTheme(QStringLiteral("document-open-recent")),
                                     tr("&Recent Comparisons"));
    rebuildRecentMenu();

    fileMenu->addSeparator();

    auto *saveAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("document-save")),
                                        tr("&Save changes"));
    saveAct->setShortcut(QKeySequence::Save);
    connect(saveAct, &QAction::triggered, this, [this]() {
        if (auto *m = activeMergeWidget()) {
            m->saveMerged();
        } else if (auto *v = activeDiffViewer()) {
            v->saveAllModified();
        }
    });

    auto *exportAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("document-export"),
                                                           QIcon::fromTheme(QStringLiteral("text-html"))),
                                          tr("&Export Comparison Report..."));
    exportAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
    connect(exportAct, &QAction::triggered, this, &MainWindow::onExportReport);

    auto *refreshAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("view-refresh")),
                                           tr("&Reload comparison"));
    refreshAct->setShortcut(QKeySequence::Refresh);
    connect(refreshAct, &QAction::triggered, this, &MainWindow::onRefreshCurrent);

    auto *closeTabAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("tab-close")),
                                            tr("&Close tab"));
    closeTabAct->setShortcut(QKeySequence::Close);
    connect(closeTabAct, &QAction::triggered, this, [this]() {
        onCloseTab(m_tabs->currentIndex());
    });

    fileMenu->addSeparator();

    QMenu *langMenu = fileMenu->addMenu(tr("&Language"));
    auto *langGroup = new QActionGroup(this);
    langGroup->setExclusive(true);

    QSettings settings;
    const QString currentLang = settings.value(QStringLiteral("ui/language"), QStringLiteral("system")).toString();

    auto addLangAction = [this, langMenu, langGroup, &currentLang](const QString &label, const QString &code) {
        QAction *act = langMenu->addAction(label);
        act->setCheckable(true);
        act->setChecked(currentLang == code);
        langGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, code]() {
            onSelectLanguage(code);
        });
    };

    addLangAction(tr("System default"), QStringLiteral("system"));
    addLangAction(QStringLiteral("English"), QStringLiteral("en"));
    addLangAction(QStringLiteral("Español"), QStringLiteral("es"));

    fileMenu->addSeparator();

    auto *quitAct = fileMenu->addAction(QIcon::fromTheme(QStringLiteral("application-exit")),
                                        tr("&Quit"));
    quitAct->setShortcut(QKeySequence::Quit);
    connect(quitAct, &QAction::triggered, this, &QWidget::close);

    QMenu *editMenu = menuBar()->addMenu(tr("&Edit"));

    auto *undoAct = editMenu->addAction(QIcon::fromTheme(QStringLiteral("edit-undo")),
                                        tr("&Undo"));
    undoAct->setShortcut(QKeySequence::Undo);
    connect(undoAct, &QAction::triggered, this, [this]() {
        if (auto *v = activeDiffViewer()) {
            v->undoEdit();
        }
    });

    auto *redoAct = editMenu->addAction(QIcon::fromTheme(QStringLiteral("edit-redo")),
                                        tr("&Redo"));
    redoAct->setShortcut(QKeySequence::Redo);
    connect(redoAct, &QAction::triggered, this, [this]() {
        if (auto *v = activeDiffViewer()) {
            v->redoEdit();
        }
    });

    editMenu->addSeparator();

    auto *copyBlockRightAct = editMenu->addAction(QIcon::fromTheme(QStringLiteral("go-next")),
                                                  tr("Copy difference block Left → Right"));
    copyBlockRightAct->setShortcut(QKeySequence(QStringLiteral("Alt+Right")));
    connect(copyBlockRightAct, &QAction::triggered, this, [this]() {
        if (auto *v = activeDiffViewer()) {
            v->copyActiveHunkLeftToRight();
        }
    });

    auto *copyBlockLeftAct = editMenu->addAction(QIcon::fromTheme(QStringLiteral("go-previous")),
                                                 tr("Copy difference block Right → Left"));
    copyBlockLeftAct->setShortcut(QKeySequence(QStringLiteral("Alt+Left")));
    connect(copyBlockLeftAct, &QAction::triggered, this, [this]() {
        if (auto *v = activeDiffViewer()) {
            v->copyActiveHunkRightToLeft();
        }
    });

    auto *copyLinesRightAct = editMenu->addAction(tr("Copy selected differing lines Left → Right"));
    copyLinesRightAct->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+Right")));
    connect(copyLinesRightAct, &QAction::triggered, this, [this]() {
        if (auto *v = activeDiffViewer()) {
            v->copySelectedLinesLeftToRight();
        }
    });

    auto *copyLinesLeftAct = editMenu->addAction(tr("Copy selected differing lines Right → Left"));
    copyLinesLeftAct->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+Left")));
    connect(copyLinesLeftAct, &QAction::triggered, this, [this]() {
        if (auto *v = activeDiffViewer()) {
            v->copySelectedLinesRightToLeft();
        }
    });

    QMenu *navMenu = menuBar()->addMenu(tr("&Navigate"));

    auto *nextDiffAct = navMenu->addAction(QIcon::fromTheme(QStringLiteral("go-down")),
                                           tr("&Next difference"));
    nextDiffAct->setShortcut(QKeySequence(Qt::Key_F7));
    connect(nextDiffAct, &QAction::triggered, this, &MainWindow::onNextDiff);

    auto *prevDiffAct = navMenu->addAction(QIcon::fromTheme(QStringLiteral("go-up")),
                                           tr("&Previous difference"));
    prevDiffAct->setShortcut(QKeySequence(QStringLiteral("Shift+F7")));
    connect(prevDiffAct, &QAction::triggered, this, &MainWindow::onPrevDiff);

    navMenu->addSeparator();

    auto *findAct = navMenu->addAction(QIcon::fromTheme(QStringLiteral("edit-find")),
                                       tr("&Find in file / Filter tree..."));
    findAct->setShortcut(QKeySequence::Find);
    connect(findAct, &QAction::triggered, this, &MainWindow::onContextualFind);

    auto *filterAct = navMenu->addAction(QIcon::fromTheme(QStringLiteral("view-filter")),
                                         tr("Filter &folder tree..."));
    filterAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F")));
    connect(filterAct, &QAction::triggered, this, &MainWindow::onFocusFilter);

    auto *gotoAct = navMenu->addAction(tr("&Go to line..."));
    gotoAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+G")));
    connect(gotoAct, &QAction::triggered, this, &MainWindow::onGoToLine);

    QMenu *toolsMenu = menuBar()->addMenu(tr("&Tools"));
    auto *syncAct = toolsMenu->addAction(QIcon::fromTheme(QStringLiteral("folder-sync"),
                                                          QIcon::fromTheme(QStringLiteral("view-refresh"))),
                                         tr("&Synchronize Folders..."));
    connect(syncAct, &QAction::triggered, this, [this]() {
        m_tabs->setCurrentWidget(m_folderWidget);
        m_folderWidget->openSyncDialog();
    });

    auto *gitAct = toolsMenu->addAction(QIcon::fromTheme(QStringLiteral("utilities-terminal")),
                                        tr("&Git & Dolphin Integration..."));
    connect(gitAct, &QAction::triggered, this, &MainWindow::onShowGitIntegration);

    QMenu *helpMenu = menuBar()->addMenu(tr("&Help"));
    auto *aboutAct = helpMenu->addAction(QIcon::fromTheme(QStringLiteral("help-about")),
                                         tr("About &Comparito"));
    connect(aboutAct, &QAction::triggered, this, &MainWindow::onShowAbout);
}

void MainWindow::recordRecentPair(const QString &kind, const QString &leftPath, const QString &rightPath) {
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        return;
    }
    const QString entry = kind + QLatin1Char('|') + leftPath + QLatin1Char('|') + rightPath;
    QSettings settings;
    QStringList list = settings.value(QStringLiteral("recent/pairs")).toStringList();
    list.removeAll(entry);
    list.prepend(entry);
    while (list.size() > kMaxRecentPairs) {
        list.removeLast();
    }
    settings.setValue(QStringLiteral("recent/pairs"), list);
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu() {
    if (!m_recentMenu) {
        return;
    }
    m_recentMenu->clear();
    QSettings settings;
    const QStringList list = settings.value(QStringLiteral("recent/pairs")).toStringList();
    if (list.isEmpty()) {
        QAction *empty = m_recentMenu->addAction(tr("(No recent comparisons)"));
        empty->setEnabled(false);
        return;
    }

    for (const QString &entry : list) {
        const QStringList parts = entry.split(QLatin1Char('|'));
        if (parts.size() != 3) {
            continue;
        }
        const QString kind = parts.at(0);
        const QString leftPath = parts.at(1);
        const QString rightPath = parts.at(2);
        const QString label = QStringLiteral("[%1] %2  ⇄  %3")
                                  .arg(kind == QLatin1String("folder") ? tr("Dir") : tr("File"),
                                       QFileInfo(leftPath).fileName(),
                                       QFileInfo(rightPath).fileName());
        QAction *act = m_recentMenu->addAction(
            QIcon::fromTheme(kind == QLatin1String("folder")
                                 ? QStringLiteral("folder")
                                 : QStringLiteral("text-x-generic")),
            label);
        act->setToolTip(leftPath + QStringLiteral("\n⇄ ") + rightPath);
        connect(act, &QAction::triggered, this, [this, kind, leftPath, rightPath]() {
            if (kind == QLatin1String("folder")) {
                openFolderComparison(leftPath, rightPath);
            } else {
                openFileComparison(leftPath, rightPath);
            }
        });
    }

    m_recentMenu->addSeparator();
    auto *clearAct = m_recentMenu->addAction(QIcon::fromTheme(QStringLiteral("edit-clear")),
                                             tr("Clear History"));
    connect(clearAct, &QAction::triggered, this, [this]() {
        QSettings s;
        s.remove(QStringLiteral("recent/pairs"));
        rebuildRecentMenu();
    });
}

void MainWindow::openFolderComparison(const QString &leftDir, const QString &rightDir) {
    m_tabs->setCurrentWidget(m_folderWidget);
    m_folderWidget->setPaths(leftDir, rightDir, true);
}

void MainWindow::openFileComparison(const QString &leftPath, const QString &rightPath) {
    m_tabs->setCurrentWidget(m_fileWidget);
    m_fileWidget->setFiles(leftPath, rightPath, true);
}

DiffViewerWidget *MainWindow::openScratchpad(const QString &initialLeft,
                                             const QString &initialRight) {
    ++m_scratchpadCounter;
    const QString title = tr("Scratchpad %1").arg(m_scratchpadCounter);
    auto *viewer = new DiffViewerWidget(this);
    viewer->startScratchpadSession(initialLeft, initialRight, false);
    const int idx = m_tabs->addTab(viewer, QIcon::fromTheme(QStringLiteral("edit-paste")), title);
    m_tabs->setCurrentIndex(idx);

    connect(viewer, &DiffViewerWidget::dirtyStateChanged, this, [this, viewer, title](bool dirty) {
        const int tabIdx = m_tabs->indexOf(viewer);
        if (tabIdx >= 0) {
            m_tabs->setTabText(tabIdx, dirty ? (QStringLiteral("* ") + title) : title);
        }
    });
    return viewer;
}

ThreeWayMergeWidget *MainWindow::openThreeWayMerge(const QString &localPath,
                                                   const QString &basePath,
                                                   const QString &remotePath,
                                                   const QString &outputPath) {
    auto *merge = new ThreeWayMergeWidget(this);
    const QString baseTitle = localPath.isEmpty()
                                  ? tr("3-Way Merge")
                                  : tr("Merge: %1").arg(QFileInfo(localPath).fileName());
    const int idx = m_tabs->addTab(
        merge,
        QIcon::fromTheme(QStringLiteral("vcs-merge"),
                         QIcon::fromTheme(QStringLiteral("document-edit"))),
        baseTitle);
    m_tabs->setCurrentIndex(idx);

    connect(merge, &ThreeWayMergeWidget::titleChanged, this, [this, merge](const QString &t) {
        const int tabIdx = m_tabs->indexOf(merge);
        if (tabIdx >= 0) {
            m_tabs->setTabText(tabIdx, merge->hasUnsavedChanges() ? (QStringLiteral("* ") + t) : t);
        }
    });
    connect(merge, &ThreeWayMergeWidget::dirtyStateChanged, this, [this, merge](bool dirty) {
        const int tabIdx = m_tabs->indexOf(merge);
        if (tabIdx >= 0) {
            QString t = m_tabs->tabText(tabIdx);
            if (t.startsWith(QStringLiteral("* "))) {
                t.remove(0, 2);
            }
            m_tabs->setTabText(tabIdx, dirty ? (QStringLiteral("* ") + t) : t);
        }
    });
    connect(merge, &ThreeWayMergeWidget::mergeSaved, this, [this](const QString &outPath) {
        m_lastMergeSaved = true;
        statusBar()->showMessage(tr("Merged output saved: %1").arg(outPath));
        if (m_mergeExitMode) {
            close();
        }
    });

    if (!localPath.isEmpty() || !remotePath.isEmpty()) {
        merge->loadFiles(localPath, basePath, remotePath, outputPath);
    }
    return merge;
}

DiffViewerWidget *MainWindow::activeDiffViewer() const {
    QWidget *current = m_tabs->currentWidget();
    if (current == m_folderWidget) {
        return m_folderWidget->diffViewer();
    }
    if (current == m_fileWidget) {
        return m_fileWidget->diffViewer();
    }
    return qobject_cast<DiffViewerWidget *>(current);
}

ThreeWayMergeWidget *MainWindow::activeMergeWidget() const {
    return qobject_cast<ThreeWayMergeWidget *>(m_tabs->currentWidget());
}

void MainWindow::onOpenFileInNewTab(const QString &leftPath,
                                    const QString &rightPath,
                                    const QString &title) {
    auto *viewer = new DiffViewerWidget(this);
    viewer->setReadOnlySource(m_folderWidget->isArchiveComparison());
    viewer->compareFiles(leftPath, rightPath, false);
    const int idx = m_tabs->addTab(viewer, QIcon::fromTheme(QStringLiteral("text-x-patch")), title);
    m_tabs->setCurrentIndex(idx);

    connect(viewer, &DiffViewerWidget::dirtyStateChanged, this, [this, viewer, title](bool dirty) {
        const int tabIdx = m_tabs->indexOf(viewer);
        if (tabIdx >= 0) {
            m_tabs->setTabText(tabIdx, dirty ? (QStringLiteral("* ") + title) : title);
        }
    });
    connect(viewer, &DiffViewerWidget::filesSaved,
            m_folderWidget, &FolderCompareWidget::refreshSavedPaths);
}

void MainWindow::onCloseTab(int index) {
    if (index <= 1) {
        return; // Protect the two fixed tabs
    }
    QWidget *w = m_tabs->widget(index);
    if (auto *viewer = qobject_cast<DiffViewerWidget *>(w)) {
        if (!viewer->confirmSaveOrDiscard()) {
            return;
        }
    } else if (auto *merge = qobject_cast<ThreeWayMergeWidget *>(w)) {
        if (!merge->confirmSaveOrDiscard()) {
            return;
        }
    }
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
    } else if (auto *merge = qobject_cast<ThreeWayMergeWidget *>(current)) {
        merge->nextConflict();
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
    } else if (auto *merge = qobject_cast<ThreeWayMergeWidget *>(current)) {
        merge->previousConflict();
    } else if (auto *viewer = qobject_cast<DiffViewerWidget *>(current)) {
        viewer->navigatePreviousDiff();
    }
}

void MainWindow::onContextualFind() {
    DiffViewerWidget *v = activeDiffViewer();
    if (m_tabs->currentWidget() == m_folderWidget) {
        if (v && v->hasActiveDiff() && v->isAncestorOf(QApplication::focusWidget())) {
            v->showSearchBar();
            return;
        }
        m_folderWidget->focusSearch();
        return;
    }
    if (v && v->hasActiveDiff()) {
        v->showSearchBar();
    }
}

void MainWindow::onFocusFilter() {
    m_tabs->setCurrentWidget(m_folderWidget);
    m_folderWidget->focusSearch();
}

void MainWindow::onGoToLine() {
    if (auto *v = activeDiffViewer()) {
        v->showGoToLineBar();
    }
}

void MainWindow::onExportReport() {
    QWidget *current = m_tabs->currentWidget();
    if (current == m_folderWidget && m_folderWidget->hasComparisonResult()) {
        m_folderWidget->exportHtmlReport();
    } else if (auto *v = activeDiffViewer()) {
        v->exportReport();
    }
}

void MainWindow::onShowGitIntegration() {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Git & Dolphin Integration"));
    dlg.resize(660, 400);
    auto *layout = new QVBoxLayout(&dlg);

    layout->addWidget(new QLabel(
        tr("<b>Use Comparito as your Git difftool &amp; mergetool:</b><br/>"
           "Run these commands in your terminal:"),
        &dlg));

    const QString gitCfg = QStringLiteral(
        "git config --global diff.tool comparito\n"
        "git config --global difftool.comparito.cmd 'comparito \"$LOCAL\" \"$REMOTE\"'\n"
        "git config --global difftool.prompt false\n"
        "\n"
        "git config --global merge.tool comparito\n"
        "git config --global mergetool.comparito.cmd 'comparito --merge \"$LOCAL\" \"$BASE\" \"$REMOTE\" -o \"$MERGED\"'\n"
        "git config --global mergetool.comparito.trustExitCode true\n");

    auto *gitEdit = new QPlainTextEdit(gitCfg, &dlg);
    gitEdit->setReadOnly(true);
    layout->addWidget(gitEdit, 1);

    auto *copyBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-copy")),
                                    tr("Copy Git commands"), &dlg);
    connect(copyBtn, &QPushButton::clicked, this, [gitCfg, this]() {
        QApplication::clipboard()->setText(gitCfg);
        statusBar()->showMessage(tr("Git configuration commands copied to clipboard."));
    });
    layout->addWidget(copyBtn);

    layout->addWidget(new QLabel(
        tr("<b>KDE Dolphin context menu:</b><br/>"
           "When installed via package (<code>.deb</code>) or <code>cmake --install</code>, "
           "right-click any two files/folders in Dolphin and choose <i>Comparito</i>. "
           "For AppImage, copy <code>resources/comparito-dolphin.desktop</code> to "
           "<code>~/.local/share/kio/servicemenus/</code>."),
        &dlg));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(buttons);
    dlg.exec();
}

void MainWindow::onSelectLanguage(const QString &code) {
    QSettings settings;
    const QString prev = settings.value(QStringLiteral("ui/language"), QStringLiteral("system")).toString();
    if (prev == code) {
        return;
    }
    settings.setValue(QStringLiteral("ui/language"), code);
    QMessageBox::information(
        this,
        tr("Language changed"),
        tr("Please restart Comparito to apply the selected language."));
}

void MainWindow::onShowAbout() {
    QMessageBox::about(
        this,
        tr("About Comparito"),
        tr("<h3>Comparito %1</h3>"
           "<p>Native desktop application for comparing and merging files, folders, "
           "archives and images in <b>C++20 + Qt 5 / Qt 6 Widgets</b> (KDE Plasma / Breeze &amp; Windows).</p>"
           "<p>Includes Myers two-way &amp; 3-way merge, inline syntax highlighting, "
           "JSON/XML/CSV normalization, visual image diff, .gitignore support, "
           "folder synchronization preview, HTML reports and SHA-256 binary comparison.</p>"
           "<p><b>Author:</b> <a href=\"https://github.com/igorov\">Igorov</a><br/>"
           "<b>Website:</b> "
           "<a href=\"https://igorov.github.io/comparito/\">https://igorov.github.io/comparito/</a><br/>"
           "<b>License:</b> GNU AGPL-3.0</p>")
            .arg(QApplication::applicationVersion()));
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event) {
    if (event->mimeData()->hasUrls()) {
        for (const QUrl &u : event->mimeData()->urls()) {
            if (u.isLocalFile()) {
                event->acceptProposedAction();
                return;
            }
        }
    }
    QMainWindow::dragEnterEvent(event);
}

void MainWindow::dropEvent(QDropEvent *event) {
    QStringList paths;
    for (const QUrl &u : event->mimeData()->urls()) {
        if (u.isLocalFile()) {
            paths.append(u.toLocalFile());
        }
    }
    if (paths.size() >= 2) {
        const QFileInfo a(paths.at(0));
        const QFileInfo b(paths.at(1));
        if (a.isDir() || b.isDir() ||
            ArchiveSupport::isSupportedArchivePath(paths.at(0)) ||
            ArchiveSupport::isSupportedArchivePath(paths.at(1))) {
            openFolderComparison(paths.at(0), paths.at(1));
        } else {
            openFileComparison(paths.at(0), paths.at(1));
        }
        event->acceptProposedAction();
        return;
    }
    QMainWindow::dropEvent(event);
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
    if (m_folderWidget && m_folderWidget->diffViewer() &&
        !m_folderWidget->diffViewer()->confirmSaveOrDiscard()) {
        event->ignore();
        return;
    }
    if (m_fileWidget && m_fileWidget->diffViewer() &&
        !m_fileWidget->diffViewer()->confirmSaveOrDiscard()) {
        event->ignore();
        return;
    }
    for (int i = 2; i < m_tabs->count(); ++i) {
        if (auto *viewer = qobject_cast<DiffViewerWidget *>(m_tabs->widget(i))) {
            if (!viewer->confirmSaveOrDiscard()) {
                event->ignore();
                return;
            }
        } else if (auto *merge = qobject_cast<ThreeWayMergeWidget *>(m_tabs->widget(i))) {
            if (!merge->confirmSaveOrDiscard()) {
                event->ignore();
                return;
            }
        }
    }
    saveWindowState();
    QMainWindow::closeEvent(event);
}

} // namespace comparito
