#include "ui/FolderCompareWidget.h"

#include "core/ArchiveSupport.h"
#include "core/HtmlReportGenerator.h"
#include "models/FolderFilterProxyModel.h"
#include "models/FolderTreeModel.h"
#include "ui/DiffViewerWidget.h"
#include "ui/FolderSyncDialog.h"
#include "ui/PathHistoryCombo.h"

#include <QApplication>
#include <QCheckBox>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QClipboard>
#include <QComboBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QThread>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

namespace comparito {

FolderCompareWidget::FolderCompareWidget(QWidget *parent)
    : QWidget(parent) {
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(6);

    // Fila de selectores de carpetas
    auto *pathLayout = new QHBoxLayout();

    m_leftEdit = new PathHistoryCombo(QStringLiteral("history/folderLeft"),
                                      PathHistoryCombo::PathKind::FoldersOrArchives, this);
    m_leftEdit->setMinimumWidth(80);
    m_leftEdit->setPlaceholderText(tr("Left folder or archive (.zip/.tar.gz)..."));

    auto *leftBrowseBtn = new QToolButton(this);
    leftBrowseBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-open-folder")));
    leftBrowseBtn->setToolTip(tr("Select left folder (arrow: open archive)"));
    leftBrowseBtn->setPopupMode(QToolButton::MenuButtonPopup);
    auto *leftBrowseMenu = new QMenu(leftBrowseBtn);
    leftBrowseMenu->addAction(QIcon::fromTheme(QStringLiteral("folder")), tr("Select folder..."),
                              this, &FolderCompareWidget::browseLeftFolder);
    leftBrowseMenu->addAction(QIcon::fromTheme(QStringLiteral("application-zip")),
                              tr("Select archive (.zip, .tar, .tar.gz)..."),
                              this, [this]() { browseArchive(true); });
    leftBrowseMenu->addSeparator();
    leftBrowseMenu->addAction(tr("Clear recent paths"), this, [this]() { m_leftEdit->clearHistory(); });
    leftBrowseBtn->setMenu(leftBrowseMenu);

    auto *swapBtn = new QToolButton(this);
    swapBtn->setIcon(QIcon::fromTheme(QStringLiteral("object-flip-horizontal"),
                                        QIcon::fromTheme(QStringLiteral("view-refresh"))));
    swapBtn->setText(QStringLiteral("⇄"));
    swapBtn->setToolTip(tr("Swap folders"));

    m_rightEdit = new PathHistoryCombo(QStringLiteral("history/folderRight"),
                                       PathHistoryCombo::PathKind::FoldersOrArchives, this);
    m_rightEdit->setMinimumWidth(80);
    m_rightEdit->setPlaceholderText(tr("Right folder or archive (.zip/.tar.gz)..."));

    auto *rightBrowseBtn = new QToolButton(this);
    rightBrowseBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-open-folder")));
    rightBrowseBtn->setToolTip(tr("Select right folder (arrow: open archive)"));
    rightBrowseBtn->setPopupMode(QToolButton::MenuButtonPopup);
    auto *rightBrowseMenu = new QMenu(rightBrowseBtn);
    rightBrowseMenu->addAction(QIcon::fromTheme(QStringLiteral("folder")), tr("Select folder..."),
                               this, &FolderCompareWidget::browseRightFolder);
    rightBrowseMenu->addAction(QIcon::fromTheme(QStringLiteral("application-zip")),
                               tr("Select archive (.zip, .tar, .tar.gz)..."),
                               this, [this]() { browseArchive(false); });
    rightBrowseMenu->addSeparator();
    rightBrowseMenu->addAction(tr("Clear recent paths"), this, [this]() { m_rightEdit->clearHistory(); });
    rightBrowseBtn->setMenu(rightBrowseMenu);

    m_modeCombo = new QComboBox(this);
    m_modeCombo->addItem(tr("Byte-by-byte"));
    m_modeCombo->addItem(tr("Size + date"));
    m_modeCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_modeCombo->setMinimumContentsLength(12);
    m_modeCombo->setToolTip(tr("File comparison criterion (Byte-by-byte / Fast: size + date)"));

    m_compareBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")),
                                   tr("Compare"), this);
    m_compareBtn->setDefault(true);

    pathLayout->addWidget(new QLabel(tr("Left:"), this));
    pathLayout->addWidget(m_leftEdit, 1);
    pathLayout->addWidget(leftBrowseBtn);
    pathLayout->addWidget(swapBtn);
    pathLayout->addWidget(new QLabel(tr("Right:"), this));
    pathLayout->addWidget(m_rightEdit, 1);
    pathLayout->addWidget(rightBrowseBtn);
    pathLayout->addWidget(m_modeCombo);
    pathLayout->addWidget(m_compareBtn);
    mainLayout->addLayout(pathLayout);

    // Fila de filtros y exclusiones
    auto *filterLayout = new QHBoxLayout();

    auto makeFilterBtn = [this](const QString &text, bool checked) {
        auto *btn = new QToolButton(this);
        btn->setText(text);
        btn->setCheckable(true);
        btn->setChecked(checked);
        return btn;
    };

    m_filterModifiedBtn = makeFilterBtn(tr("Modified (0)"), true);
    m_filterLeftOnlyBtn = makeFilterBtn(tr("Left only (0)"), true);
    m_filterRightOnlyBtn = makeFilterBtn(tr("Right only (0)"), true);
    m_filterIdenticalBtn = makeFilterBtn(tr("Identical (0)"), false);

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setMinimumWidth(100);
    m_searchEdit->setPlaceholderText(tr("Filter... (Ctrl+F)"));
    m_searchEdit->setClearButtonEnabled(true);

    m_ignoreEdit = new QLineEdit(this);
    m_ignoreEdit->setMinimumWidth(80);
    m_ignoreEdit->setPlaceholderText(QStringLiteral(".git, build, target, node_modules"));
    QSettings settings;
    const QString savedIgnore = settings.value(
        QStringLiteral("folder/ignorePatterns"),
        QStringLiteral(".git, build, target, node_modules, __pycache__")).toString();
    m_ignoreEdit->setText(savedIgnore);
    m_ignoreEdit->setMaximumWidth(200);
    m_ignoreEdit->setToolTip(tr("Comma-separated glob patterns to ignore while comparing"));

    filterLayout->addWidget(m_filterModifiedBtn);
    filterLayout->addWidget(m_filterLeftOnlyBtn);
    filterLayout->addWidget(m_filterRightOnlyBtn);
    filterLayout->addWidget(m_filterIdenticalBtn);
    filterLayout->addSpacing(8);
    filterLayout->addWidget(m_searchEdit, 1);
    filterLayout->addWidget(new QLabel(tr("Ignore:"), this));
    filterLayout->addWidget(m_ignoreEdit);

    m_gitIgnoreCheck = new QCheckBox(QStringLiteral(".gitignore"), this);
    m_gitIgnoreCheck->setToolTip(tr("Skip files ignored by .gitignore rules found in each folder"));
    m_gitIgnoreCheck->setChecked(settings.value(QStringLiteral("folder/respectGitIgnore"), true).toBool());
    filterLayout->addWidget(m_gitIgnoreCheck);

    m_syncBtn = new QToolButton(this);
    m_syncBtn->setIcon(QIcon::fromTheme(QStringLiteral("folder-sync"),
                                        QIcon::fromTheme(QStringLiteral("view-refresh"))));
    m_syncBtn->setText(tr("Synchronize..."));
    m_syncBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_syncBtn->setToolTip(tr("Preview and synchronize both folders (mirror, update or two-way)"));
    m_syncBtn->setEnabled(false);
    filterLayout->addWidget(m_syncBtn);

    m_exportBtn = new QToolButton(this);
    m_exportBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-export"),
                                          QIcon::fromTheme(QStringLiteral("text-html"))));
    m_exportBtn->setText(tr("Report"));
    m_exportBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_exportBtn->setToolTip(tr("Export folder comparison as an HTML report"));
    m_exportBtn->setEnabled(false);
    filterLayout->addWidget(m_exportBtn);
    mainLayout->addLayout(filterLayout);

    // Barra de progreso durante escaneo
    auto *progressLayout = new QHBoxLayout();
    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 0);
    m_progressBar->setVisible(false);
    m_progressBar->setMaximumHeight(14);
    m_statusLabel = new QLabel(tr("Choose two folders to start comparing."), this);
    m_statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_statusLabel->setMinimumWidth(0);
    progressLayout->addWidget(m_progressBar, 1);
    progressLayout->addWidget(m_statusLabel, 2);
    mainLayout->addLayout(progressLayout);

    // Panel Maestro-Detalle: doble arbol sincronizado (estilo Beyond Compare / Araxis Merge) arriba, diff abajo
    m_splitter = new QSplitter(Qt::Vertical, this);

    m_model = new FolderTreeModel(this);
    m_proxy = new FolderFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setShowIdentical(false);

    m_treesSplitter = new QSplitter(Qt::Horizontal, this);

    // Panel izquierdo
    auto *leftContainer = new QWidget(m_treesSplitter);
    leftContainer->setMinimumWidth(0);
    auto *leftLayout = new QVBoxLayout(leftContainer);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(2);
    m_leftPaneHeader = new QLabel(tr("Left folder"), leftContainer);
    m_leftPaneHeader->setContentsMargins(6, 2, 6, 2);
    m_leftPaneHeader->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_leftPaneHeader->setMinimumWidth(0);
    m_leftPaneHeader->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont headerFont = m_leftPaneHeader->font();
    headerFont.setBold(true);
    m_leftPaneHeader->setFont(headerFont);

    m_leftTreeView = new QTreeView(leftContainer);
    m_leftTreeView->setMinimumWidth(0);
    m_leftTreeView->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    m_leftTreeView->setModel(m_proxy);
    m_leftTreeView->setAlternatingRowColors(true);
    m_leftTreeView->setUniformRowHeights(true);
    m_leftTreeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_leftTreeView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_leftTreeView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_leftTreeView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    leftLayout->addWidget(m_leftPaneHeader);
    leftLayout->addWidget(m_leftTreeView, 1);

    // Panel derecho
    auto *rightContainer = new QWidget(m_treesSplitter);
    rightContainer->setMinimumWidth(0);
    auto *rightLayout = new QVBoxLayout(rightContainer);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(2);
    m_rightPaneHeader = new QLabel(tr("Right folder"), rightContainer);
    m_rightPaneHeader->setContentsMargins(6, 2, 6, 2);
    m_rightPaneHeader->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_rightPaneHeader->setMinimumWidth(0);
    m_rightPaneHeader->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_rightPaneHeader->setFont(headerFont);

    m_rightTreeView = new QTreeView(rightContainer);
    m_rightTreeView->setMinimumWidth(0);
    m_rightTreeView->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    m_rightTreeView->setModel(m_proxy);
    m_rightTreeView->setAlternatingRowColors(true);
    m_rightTreeView->setUniformRowHeights(true);
    m_rightTreeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_rightTreeView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_rightTreeView->setContextMenuPolicy(Qt::CustomContextMenu);
    rightLayout->addWidget(m_rightPaneHeader);
    rightLayout->addWidget(m_rightTreeView, 1);

    m_treesSplitter->addWidget(leftContainer);
    m_treesSplitter->addWidget(rightContainer);
    m_treesSplitter->setStretchFactor(0, 1);
    m_treesSplitter->setStretchFactor(1, 1);
    m_treesSplitter->setSizes({1, 1});

    configureTreeColumns();

    m_diffViewer = new DiffViewerWidget(this);
    connect(m_diffViewer, &DiffViewerWidget::filesSaved,
            this, &FolderCompareWidget::refreshSavedPaths);

    m_splitter->addWidget(m_treesSplitter);
    m_splitter->addWidget(m_diffViewer);
    m_splitter->setSizes({340, 340});
    mainLayout->addWidget(m_splitter, 1);

    // Conexiones de controles superiores
    connect(leftBrowseBtn, &QToolButton::clicked, this, &FolderCompareWidget::browseLeftFolder);
    connect(rightBrowseBtn, &QToolButton::clicked, this, &FolderCompareWidget::browseRightFolder);
    connect(swapBtn, &QToolButton::clicked, this, &FolderCompareWidget::swapFolders);
    connect(m_compareBtn, &QPushButton::clicked, this, &FolderCompareWidget::onCompareOrCancelClicked);

    connect(m_leftEdit, &PathHistoryCombo::returnPressed, this, &FolderCompareWidget::startComparison);
    connect(m_rightEdit, &PathHistoryCombo::returnPressed, this, &FolderCompareWidget::startComparison);
    connect(m_leftEdit, &PathHistoryCombo::pathsDropped, this, [this](const QStringList &p) {
        onPathsDropped(true, p);
    });
    connect(m_rightEdit, &PathHistoryCombo::pathsDropped, this, [this](const QStringList &p) {
        onPathsDropped(false, p);
    });
    connect(m_syncBtn, &QToolButton::clicked, this, &FolderCompareWidget::openSyncDialog);
    connect(m_exportBtn, &QToolButton::clicked, this, &FolderCompareWidget::exportHtmlReport);

    connect(m_filterModifiedBtn, &QToolButton::toggled, m_proxy, &FolderFilterProxyModel::setShowModified);
    connect(m_filterLeftOnlyBtn, &QToolButton::toggled, m_proxy, &FolderFilterProxyModel::setShowLeftOnly);
    connect(m_filterRightOnlyBtn, &QToolButton::toggled, m_proxy, &FolderFilterProxyModel::setShowRightOnly);
    connect(m_filterIdenticalBtn, &QToolButton::toggled, m_proxy, &FolderFilterProxyModel::setShowIdentical);
    connect(m_searchEdit, &QLineEdit::textChanged, m_proxy, &FolderFilterProxyModel::setSearchText);

    // Sincronizacion bidireccional de scroll, seleccion y expansion entre ambos arboles
    connect(m_leftTreeView->verticalScrollBar(), &QScrollBar::valueChanged,
            this, &FolderCompareWidget::syncVerticalScroll);
    connect(m_rightTreeView->verticalScrollBar(), &QScrollBar::valueChanged,
            this, &FolderCompareWidget::syncVerticalScroll);

    connect(m_leftTreeView, &QTreeView::expanded, this, &FolderCompareWidget::onTreeExpanded);
    connect(m_rightTreeView, &QTreeView::expanded, this, &FolderCompareWidget::onTreeExpanded);
    connect(m_leftTreeView, &QTreeView::collapsed, this, &FolderCompareWidget::onTreeCollapsed);
    connect(m_rightTreeView, &QTreeView::collapsed, this, &FolderCompareWidget::onTreeCollapsed);

    connect(m_leftTreeView->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &FolderCompareWidget::onSelectionChanged);
    connect(m_rightTreeView->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &FolderCompareWidget::onSelectionChanged);

    connect(m_leftTreeView, &QTreeView::doubleClicked,
            this, &FolderCompareWidget::onTreeDoubleClicked);
    connect(m_rightTreeView, &QTreeView::doubleClicked,
            this, &FolderCompareWidget::onTreeDoubleClicked);

    connect(m_leftTreeView, &QTreeView::customContextMenuRequested,
            this, &FolderCompareWidget::onContextMenuRequested);
    connect(m_rightTreeView, &QTreeView::customContextMenuRequested,
            this, &FolderCompareWidget::onContextMenuRequested);

    // Restaurar ultimas carpetas si existen
    const QString lastLeft = settings.value(QStringLiteral("folder/lastLeft")).toString();
    const QString lastRight = settings.value(QStringLiteral("folder/lastRight")).toString();
    if (!lastLeft.isEmpty()) {
        m_leftEdit->setText(lastLeft);
    }
    if (!lastRight.isEmpty()) {
        m_rightEdit->setText(lastRight);
    }
    updatePaneHeaders();
}

FolderCompareWidget::~FolderCompareWidget() {
    cancelComparison();
    if (m_workerThread) {
        m_workerThread->quit();
        m_workerThread->wait();
    }
}

void FolderCompareWidget::configureTreeColumns() {
    // Arbol izquierdo: Nombre | Tamaño | Modificado | Estado (simbolo central)
    m_leftTreeView->setColumnHidden(FolderTreeModel::ColRightName, true);
    m_leftTreeView->setColumnHidden(FolderTreeModel::ColRightSize, true);
    m_leftTreeView->setColumnHidden(FolderTreeModel::ColRightModified, true);
    m_leftTreeView->header()->setStretchLastSection(false);
    m_leftTreeView->header()->setMinimumSectionSize(44);
    m_leftTreeView->header()->setSectionResizeMode(FolderTreeModel::ColLeftName, QHeaderView::Stretch);
    m_leftTreeView->header()->setSectionResizeMode(FolderTreeModel::ColLeftSize, QHeaderView::Interactive);
    m_leftTreeView->header()->setSectionResizeMode(FolderTreeModel::ColLeftModified, QHeaderView::Interactive);
    m_leftTreeView->header()->setSectionResizeMode(FolderTreeModel::ColStatus, QHeaderView::Fixed);
    m_leftTreeView->setColumnWidth(FolderTreeModel::ColLeftSize, 80);
    m_leftTreeView->setColumnWidth(FolderTreeModel::ColLeftModified, 138);
    m_leftTreeView->setColumnWidth(FolderTreeModel::ColStatus, 54);

    // Arbol derecho: Nombre | Tamaño | Modificado (con la jerarquia en ColRightName)
    m_rightTreeView->setTreePosition(FolderTreeModel::ColRightName);
    m_rightTreeView->setColumnHidden(FolderTreeModel::ColLeftName, true);
    m_rightTreeView->setColumnHidden(FolderTreeModel::ColLeftSize, true);
    m_rightTreeView->setColumnHidden(FolderTreeModel::ColLeftModified, true);
    m_rightTreeView->setColumnHidden(FolderTreeModel::ColStatus, true);
    m_rightTreeView->header()->setStretchLastSection(false);
    m_rightTreeView->header()->setMinimumSectionSize(44);
    m_rightTreeView->header()->setSectionResizeMode(FolderTreeModel::ColRightName, QHeaderView::Stretch);
    m_rightTreeView->header()->setSectionResizeMode(FolderTreeModel::ColRightSize, QHeaderView::Interactive);
    m_rightTreeView->header()->setSectionResizeMode(FolderTreeModel::ColRightModified, QHeaderView::Interactive);
    m_rightTreeView->setColumnWidth(FolderTreeModel::ColRightSize, 80);
    m_rightTreeView->setColumnWidth(FolderTreeModel::ColRightModified, 138);
}

void FolderCompareWidget::updatePaneHeaders() {
    const QString left = leftRoot();
    const QString right = rightRoot();
    m_leftPaneHeader->setText(left.isEmpty() ? tr("Left folder") : left);
    m_leftPaneHeader->setToolTip(left);
    m_rightPaneHeader->setText(right.isEmpty() ? tr("Right folder") : right);
    m_rightPaneHeader->setToolTip(right);
}

QString FolderCompareWidget::leftRoot() const {
    return m_leftEdit->text().trimmed();
}

QString FolderCompareWidget::rightRoot() const {
    return m_rightEdit->text().trimmed();
}

void FolderCompareWidget::setPaths(const QString &leftDir, const QString &rightDir, bool autoCompare) {
    m_leftEdit->setText(QDir::cleanPath(leftDir));
    m_rightEdit->setText(QDir::cleanPath(rightDir));
    updatePaneHeaders();
    if (autoCompare) {
        startComparison();
    }
}

void FolderCompareWidget::focusSearch() {
    m_searchEdit->setFocus();
    m_searchEdit->selectAll();
}

void FolderCompareWidget::navigateNextDiff() {
    m_diffViewer->navigateNextDiff();
}

void FolderCompareWidget::navigatePreviousDiff() {
    m_diffViewer->navigatePreviousDiff();
}

void FolderCompareWidget::browseLeftFolder() {
    const QString startDir = m_leftEdit->text().isEmpty() ? QDir::homePath() : m_leftEdit->text();
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Select left folder"), startDir);
    if (!dir.isEmpty()) {
        m_leftEdit->setText(dir);
        updatePaneHeaders();
    }
}

void FolderCompareWidget::browseRightFolder() {
    const QString startDir = m_rightEdit->text().isEmpty() ? QDir::homePath() : m_rightEdit->text();
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Select right folder"), startDir);
    if (!dir.isEmpty()) {
        m_rightEdit->setText(dir);
        updatePaneHeaders();
    }
}

void FolderCompareWidget::swapFolders() {
    const QString left = m_leftEdit->text();
    m_leftEdit->setText(m_rightEdit->text());
    m_rightEdit->setText(left);
    updatePaneHeaders();
    if (!m_leftEdit->text().isEmpty() && !m_rightEdit->text().isEmpty()) {
        startComparison();
    }
}

FolderCompareOptions FolderCompareWidget::buildOptions() const {
    FolderCompareOptions opts;
    opts.mode = (m_modeCombo->currentIndex() == 0)
                    ? FolderCompareMode::ByteByByte
                    : FolderCompareMode::SizeAndMtime;
    opts.respectGitIgnore = m_gitIgnoreCheck->isChecked();
    opts.ignorePatterns.clear();
    const QStringList parts = m_ignoreEdit->text().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) {
            opts.ignorePatterns.append(trimmed);
        }
    }
    return opts;
}

void FolderCompareWidget::onCompareOrCancelClicked() {
    if (m_isBusy) {
        cancelComparison();
    } else {
        startComparison();
    }
}

void FolderCompareWidget::setBusy(bool busy) {
    m_isBusy = busy;
    m_progressBar->setVisible(busy);
    updateActionButtons();
    if (busy) {
        m_compareBtn->setText(tr("Cancel"));
        m_compareBtn->setIcon(QIcon::fromTheme(QStringLiteral("process-stop")));
    } else {
        m_compareBtn->setText(tr("Compare"));
        m_compareBtn->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    }
}

void FolderCompareWidget::startComparison() {
    if (m_isBusy) {
        return;
    }
    if (!m_diffViewer->confirmSaveOrDiscard()) {
        return;
    }
    m_activeEntry = nullptr;

    const QString left = leftRoot();
    const QString right = rightRoot();

    if (left.isEmpty() || right.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Comparito"),
                                 tr("Select both folders before comparing."));
        return;
    }

    updatePaneHeaders();

    QSettings settings;
    settings.setValue(QStringLiteral("folder/lastLeft"), left);
    settings.setValue(QStringLiteral("folder/lastRight"), right);
    settings.setValue(QStringLiteral("folder/ignorePatterns"), m_ignoreEdit->text().trimmed());
    settings.setValue(QStringLiteral("folder/respectGitIgnore"), m_gitIgnoreCheck->isChecked());
    m_leftEdit->addToHistory(left);
    m_rightEdit->addToHistory(right);
    emit comparisonStarted(left, right);

    m_diffViewer->clearView(tr("Scanning folders..."));
    m_model->clear();
    setBusy(true);
    m_statusLabel->setText(tr("Scanning..."));

    const FolderCompareOptions options = buildOptions();

    m_workerThread = new QThread(this);
    m_comparator = new FolderComparator();
    m_comparator->moveToThread(m_workerThread);

    connect(m_comparator, &FolderComparator::progressUpdated,
            this, &FolderCompareWidget::onScanProgress, Qt::QueuedConnection);

    connect(m_workerThread, &QThread::started, this, [this, left, right, options]() {
        m_pendingResult = m_comparator->compare(left, right, options);
        QMetaObject::invokeMethod(this, &FolderCompareWidget::onComparisonFinished, Qt::QueuedConnection);
    }, Qt::DirectConnection);

    connect(m_workerThread, &QThread::finished, m_comparator, &QObject::deleteLater);
    m_workerThread->start();
}

void FolderCompareWidget::cancelComparison() {
    if (m_comparator) {
        m_comparator->cancel();
    }
}

void FolderCompareWidget::onScanProgress(int scanned, const QString &relativePath) {
    m_statusLabel->setText(tr("Scanned %1 items — %2").arg(scanned).arg(relativePath));
}

void FolderCompareWidget::onComparisonFinished() {
    if (m_workerThread) {
        m_workerThread->quit();
        m_workerThread->wait();
        m_workerThread->deleteLater();
        m_workerThread = nullptr;
        m_comparator = nullptr;
    }

    setBusy(false);

    if (!m_pendingResult.errorMessage.isEmpty()) {
        m_statusLabel->setText(m_pendingResult.errorMessage);
        m_diffViewer->clearView(m_pendingResult.errorMessage);
        QMessageBox::warning(this, tr("Error comparing folders"), m_pendingResult.errorMessage);
        return;
    }

    m_effectiveLeftRoot = m_pendingResult.effectiveLeftRoot;
    m_effectiveRightRoot = m_pendingResult.effectiveRightRoot;
    m_leftArchiveDir = m_pendingResult.leftArchiveTempDir;
    m_rightArchiveDir = m_pendingResult.rightArchiveTempDir;
    m_leftIsArchive = m_pendingResult.leftIsArchive;
    m_rightIsArchive = m_pendingResult.rightIsArchive;
    m_diffViewer->setReadOnlySource(isArchiveComparison());

    m_model->setRootEntry(std::move(m_pendingResult.root));
    updateActionButtons();

    m_syncingExpand = true;
    m_leftTreeView->expandToDepth(1);
    m_rightTreeView->expandToDepth(1);
    m_syncingExpand = false;

    updateFilterBadges();

    FolderEntry *root = m_model->rootEntry();
    if (root) {
        const QString summary = m_pendingResult.cancelled
                                    ? tr("Comparison cancelled (partial results): %1 different, %2 identical")
                                          .arg(root->totalDiffCount())
                                          .arg(root->identicalCount)
                                    : tr("Ready: %1 modified, %2 left only, %3 right only, %4 identical")
                                          .arg(root->modifiedCount)
                                          .arg(root->leftOnlyCount)
                                          .arg(root->rightOnlyCount)
                                          .arg(root->identicalCount);
        m_statusLabel->setText(summary);
        emit statusMessageRequested(summary);
    }

    m_diffViewer->clearView(tr("Click a file in either pane to see what changed."));
}

void FolderCompareWidget::updateFilterBadges() {
    FolderEntry *root = m_model->rootEntry();
    if (!root) {
        m_filterModifiedBtn->setText(tr("Modified (0)"));
        m_filterLeftOnlyBtn->setText(tr("Left only (0)"));
        m_filterRightOnlyBtn->setText(tr("Right only (0)"));
        m_filterIdenticalBtn->setText(tr("Identical (0)"));
        return;
    }
    m_filterModifiedBtn->setText(tr("Modified (%1)").arg(root->modifiedCount));
    m_filterLeftOnlyBtn->setText(tr("Left only (%1)").arg(root->leftOnlyCount));
    m_filterRightOnlyBtn->setText(tr("Right only (%1)").arg(root->rightOnlyCount));
    m_filterIdenticalBtn->setText(tr("Identical (%1)").arg(root->identicalCount));
}

void FolderCompareWidget::syncVerticalScroll(int value) {
    if (m_syncingScroll) {
        return;
    }
    m_syncingScroll = true;
    auto *src = qobject_cast<QScrollBar *>(sender());
    if (src == m_leftTreeView->verticalScrollBar()) {
        m_rightTreeView->verticalScrollBar()->setValue(value);
    } else if (src == m_rightTreeView->verticalScrollBar()) {
        m_leftTreeView->verticalScrollBar()->setValue(value);
    }
    m_syncingScroll = false;
}

void FolderCompareWidget::onTreeExpanded(const QModelIndex &proxyIndex) {
    if (m_syncingExpand || !proxyIndex.isValid()) {
        return;
    }
    m_syncingExpand = true;
    const QModelIndex rowRoot = proxyIndex.siblingAtColumn(0);
    if (sender() == m_leftTreeView) {
        m_rightTreeView->setExpanded(rowRoot, true);
    } else if (sender() == m_rightTreeView) {
        m_leftTreeView->setExpanded(rowRoot, true);
    }
    m_syncingExpand = false;
}

void FolderCompareWidget::onTreeCollapsed(const QModelIndex &proxyIndex) {
    if (m_syncingExpand || !proxyIndex.isValid()) {
        return;
    }
    m_syncingExpand = true;
    const QModelIndex rowRoot = proxyIndex.siblingAtColumn(0);
    if (sender() == m_leftTreeView) {
        m_rightTreeView->setExpanded(rowRoot, false);
    } else if (sender() == m_rightTreeView) {
        m_leftTreeView->setExpanded(rowRoot, false);
    }
    m_syncingExpand = false;
}

QString FolderCompareWidget::resolvedEntryPath(const FolderEntry *entry, bool leftSide) const {
    if (!entry) {
        return {};
    }
    const QString existing = leftSide ? entry->leftPath : entry->rightPath;
    if (!existing.isEmpty()) {
        return existing;
    }
    const QString root = effectiveRoot(leftSide);
    if (root.isEmpty() || entry->relativePath.isEmpty()) {
        return {};
    }
    return QDir(root).filePath(entry->relativePath);
}

void FolderCompareWidget::refreshEntryAfterSave(FolderEntry *entry) {
    if (!entry || !m_model->rootEntry()) {
        return;
    }

    const QString lPath = resolvedEntryPath(entry, true);
    const QString rPath = resolvedEntryPath(entry, false);
    const QFileInfo lFi(lPath);
    const QFileInfo rFi(rPath);

    entry->leftExists = !lPath.isEmpty() && lFi.exists();
    entry->rightExists = !rPath.isEmpty() && rFi.exists();

    if (entry->leftExists) {
        entry->leftPath = lFi.absoluteFilePath();
        entry->leftKind = EntryKind::File;
        entry->leftSize = lFi.size();
        entry->leftModified = lFi.lastModified();
    }
    if (entry->rightExists) {
        entry->rightPath = rFi.absoluteFilePath();
        entry->rightKind = EntryKind::File;
        entry->rightSize = rFi.size();
        entry->rightModified = rFi.lastModified();
    }

    if (entry->leftExists && entry->rightExists) {
        QString err;
        const bool same = FolderComparator::filesAreEqualByteByByte(entry->leftPath, entry->rightPath, &err);
        if (!err.isEmpty()) {
            entry->status = CompareStatus::Error;
            entry->errorMessage = err;
        } else {
            entry->status = same ? CompareStatus::Identical : CompareStatus::Modified;
            entry->errorMessage.clear();
        }
    } else if (entry->leftExists) {
        entry->status = CompareStatus::LeftOnly;
    } else if (entry->rightExists) {
        entry->status = CompareStatus::RightOnly;
    }

    FolderComparator::aggregateCounts(m_model->rootEntry());
    m_model->notifyEntryUpdated(entry);
    m_proxy->invalidate();
    updateFilterBadges();

    FolderEntry *root = m_model->rootEntry();
    const QString summary = tr("Ready: %1 modified, %2 left only, %3 right only, %4 identical")
                                .arg(root->modifiedCount)
                                .arg(root->leftOnlyCount)
                                .arg(root->rightOnlyCount)
                                .arg(root->identicalCount);
    m_statusLabel->setText(summary);
    emit statusMessageRequested(tr("Saved: %1").arg(entry->relativePath));
}

void FolderCompareWidget::refreshSavedPaths(const QString &leftPath, const QString &rightPath) {
    if (m_activeEntry &&
        (resolvedEntryPath(m_activeEntry, true) == leftPath ||
         resolvedEntryPath(m_activeEntry, false) == rightPath)) {
        refreshEntryAfterSave(m_activeEntry);
        return;
    }

    FolderEntry *root = m_model->rootEntry();
    if (!root) {
        return;
    }

    auto findMatching = [&](auto &self, FolderEntry *node) -> FolderEntry * {
        for (auto &ch : node->children) {
            if (ch->kind == EntryKind::File) {
                if ((!leftPath.isEmpty() && resolvedEntryPath(ch.get(), true) == leftPath) ||
                    (!rightPath.isEmpty() && resolvedEntryPath(ch.get(), false) == rightPath)) {
                    return ch.get();
                }
            } else if (ch->kind == EntryKind::Directory) {
                if (FolderEntry *found = self(self, ch.get())) {
                    return found;
                }
            }
        }
        return nullptr;
    };

    if (FolderEntry *matched = findMatching(findMatching, root)) {
        refreshEntryAfterSave(matched);
    }
}

void FolderCompareWidget::showEntryDetail(FolderEntry *entry) {
    if (!entry) {
        return;
    }
    if (entry != m_activeEntry && !m_diffViewer->confirmSaveOrDiscard()) {
        return;
    }
    m_activeEntry = entry;

    if (entry->kind == EntryKind::Directory) {
        m_diffViewer->clearView(
            tr("Folder: %1\n%2 modified, %3 left only, %4 right only, %5 identical")
                .arg(entry->relativePath)
                .arg(entry->modifiedCount)
                .arg(entry->leftOnlyCount)
                .arg(entry->rightOnlyCount)
                .arg(entry->identicalCount));
        return;
    }
    if (entry->status == CompareStatus::TypeMismatch) {
        m_diffViewer->clearView(
            tr("Type conflict at '%1': one side is a file and the other is a folder or symlink.")
                .arg(entry->relativePath));
        return;
    }
    m_diffViewer->compareFiles(resolvedEntryPath(entry, true), resolvedEntryPath(entry, false), false);
}

void FolderCompareWidget::onSelectionChanged(const QModelIndex &current, const QModelIndex &) {
    if (m_syncingSelection || !current.isValid()) {
        return;
    }

    m_syncingSelection = true;
    const QModelIndex rowRoot = current.siblingAtColumn(0);
    if (sender() == m_leftTreeView->selectionModel()) {
        m_rightTreeView->selectionModel()->setCurrentIndex(
            rowRoot, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    } else if (sender() == m_rightTreeView->selectionModel()) {
        m_leftTreeView->selectionModel()->setCurrentIndex(
            rowRoot, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    m_syncingSelection = false;

    const QModelIndex srcIdx = m_proxy->mapToSource(rowRoot);
    FolderEntry *entry = m_model->entryFromIndex(srcIdx);
    showEntryDetail(entry);
}

void FolderCompareWidget::onTreeDoubleClicked(const QModelIndex &proxyIndex) {
    if (!proxyIndex.isValid()) {
        return;
    }
    const QModelIndex srcIdx = m_proxy->mapToSource(proxyIndex.siblingAtColumn(0));
    FolderEntry *entry = m_model->entryFromIndex(srcIdx);
    if (!entry || entry->kind == EntryKind::Directory) {
        return;
    }
    emit openFileInNewTabRequested(
        resolvedEntryPath(entry, true), resolvedEntryPath(entry, false), entry->name);
}

void FolderCompareWidget::copyFileSide(FolderEntry *entry, bool leftToRight) {
    if (!entry || entry->kind != EntryKind::File) {
        return;
    }

    if (isArchiveComparison()) {
        QMessageBox::information(this, QStringLiteral("Comparito"),
                                 tr("Archives are opened read-only; extract them to a folder to copy files."));
        return;
    }
    const QString srcPath = leftToRight ? entry->leftPath : entry->rightPath;
    const QString dstRoot = effectiveRoot(!leftToRight);
    const QString dstPath = QDir(dstRoot).filePath(entry->relativePath);

    if (srcPath.isEmpty() || !QFile::exists(srcPath)) {
        return;
    }

    const bool overwriting = QFile::exists(dstPath);
    const QString question = overwriting
                                 ? tr("Overwrite '%1' with the version from the other side?").arg(dstPath)
                                 : tr("Copy '%1' to '%2'?").arg(srcPath, dstPath);

    if (QMessageBox::question(this, tr("Confirm copy"), question) != QMessageBox::Yes) {
        return;
    }

    QFileInfo dstFi(dstPath);
    QDir().mkpath(dstFi.absolutePath());
    if (overwriting && !QFile::remove(dstPath)) {
        QMessageBox::warning(this, tr("Error"),
                             tr("Could not replace destination file:\n%1").arg(dstPath));
        return;
    }

    if (!QFile::copy(srcPath, dstPath)) {
        QMessageBox::warning(this, tr("Error"),
                             tr("Could not copy '%1' to '%2'.").arg(srcPath, dstPath));
        return;
    }

    emit statusMessageRequested(tr("Copied: %1").arg(entry->relativePath));
    startComparison();
}

void FolderCompareWidget::onContextMenuRequested(const QPoint &pos) {
    auto *sourceTree = qobject_cast<QTreeView *>(sender());
    if (!sourceTree) {
        return;
    }
    const QModelIndex proxyIdx = sourceTree->indexAt(pos);
    if (!proxyIdx.isValid()) {
        return;
    }
    const QModelIndex rowRoot = proxyIdx.siblingAtColumn(0);
    sourceTree->setCurrentIndex(rowRoot);

    FolderEntry *entry = m_model->entryFromIndex(m_proxy->mapToSource(rowRoot));
    if (!entry) {
        return;
    }

    QMenu menu(this);

    if (entry->kind == EntryKind::File) {
        auto *openTabAct = menu.addAction(QIcon::fromTheme(QStringLiteral("tab-new")),
                                          tr("Open diff in new tab"));
        connect(openTabAct, &QAction::triggered, this, [this, entry]() {
            emit openFileInNewTabRequested(
        resolvedEntryPath(entry, true), resolvedEntryPath(entry, false), entry->name);
        });

        menu.addSeparator();

        if (entry->leftExists && entry->status != CompareStatus::Identical && !isArchiveComparison()) {
            auto *copyR = menu.addAction(QIcon::fromTheme(QStringLiteral("go-next")),
                                         tr("Copy Left → Right"));
            connect(copyR, &QAction::triggered, this, [this, entry]() {
                copyFileSide(entry, true);
            });
        }
        if (entry->rightExists && entry->status != CompareStatus::Identical && !isArchiveComparison()) {
            auto *copyL = menu.addAction(QIcon::fromTheme(QStringLiteral("go-previous")),
                                         tr("Copy Right → Left"));
            connect(copyL, &QAction::triggered, this, [this, entry]() {
                copyFileSide(entry, false);
            });
        }
        menu.addSeparator();
    }

    if (entry->leftExists) {
        auto *openLeft = menu.addAction(QIcon::fromTheme(QStringLiteral("document-open")),
                                        tr("Open left folder in file manager"));
        connect(openLeft, &QAction::triggered, this, [entry]() {
            const QString dir = entry->kind == EntryKind::Directory
                                    ? entry->leftPath
                                    : QFileInfo(entry->leftPath).absolutePath();
            QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
        });
    }
    if (entry->rightExists) {
        auto *openRight = menu.addAction(QIcon::fromTheme(QStringLiteral("document-open")),
                                         tr("Open right folder in file manager"));
        connect(openRight, &QAction::triggered, this, [entry]() {
            const QString dir = entry->kind == EntryKind::Directory
                                    ? entry->rightPath
                                    : QFileInfo(entry->rightPath).absolutePath();
            QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
        });
    }

    auto *copyRelAct = menu.addAction(QIcon::fromTheme(QStringLiteral("edit-copy")),
                                      tr("Copy relative path"));
    connect(copyRelAct, &QAction::triggered, this, [entry]() {
        QApplication::clipboard()->setText(entry->relativePath);
    });

    menu.exec(sourceTree->viewport()->mapToGlobal(pos));
}

QString FolderCompareWidget::effectiveRoot(bool leftSide) const {
    const QString eff = leftSide ? m_effectiveLeftRoot : m_effectiveRightRoot;
    if (!eff.isEmpty() && m_model->rootEntry()) {
        return eff;
    }
    return leftSide ? leftRoot() : rightRoot();
}

bool FolderCompareWidget::hasComparisonResult() const {
    return m_model->rootEntry() != nullptr;
}

void FolderCompareWidget::updateActionButtons() {
    const bool hasResult = hasComparisonResult() && !m_isBusy;
    m_syncBtn->setEnabled(hasResult && !isArchiveComparison());
    m_syncBtn->setToolTip(isArchiveComparison()
                              ? tr("Synchronization is not available for read-only archives")
                              : tr("Preview and synchronize both folders (mirror, update or two-way)"));
    m_exportBtn->setEnabled(hasResult);
}

void FolderCompareWidget::browseArchive(bool leftSide) {
    PathHistoryCombo *edit = leftSide ? m_leftEdit : m_rightEdit;
    const QString start = edit->text().isEmpty() ? QDir::homePath() : QFileInfo(edit->text()).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        this,
        leftSide ? tr("Select left archive") : tr("Select right archive"),
        start,
        tr("Archives (*.zip *.tar *.tar.gz *.tgz);;All files (*)"));
    if (!path.isEmpty()) {
        edit->setText(path);
        updatePaneHeaders();
    }
}

void FolderCompareWidget::onPathsDropped(bool leftSide, const QStringList &paths) {
    if (paths.isEmpty()) {
        return;
    }
    if (paths.size() >= 2) {
        m_leftEdit->setText(paths.at(0));
        m_rightEdit->setText(paths.at(1));
        updatePaneHeaders();
        startComparison();
        return;
    }
    (leftSide ? m_leftEdit : m_rightEdit)->setText(paths.first());
    updatePaneHeaders();
    if (!leftRoot().isEmpty() && !rightRoot().isEmpty()) {
        startComparison();
    }
}

void FolderCompareWidget::openSyncDialog() {
    FolderEntry *root = m_model->rootEntry();
    if (!root || isArchiveComparison() || m_isBusy) {
        return;
    }
    if (!m_diffViewer->confirmSaveOrDiscard()) {
        return;
    }
    FolderSyncDialog dlg(root, effectiveRoot(true), effectiveRoot(false), this);
    dlg.exec();
    if (dlg.didExecute()) {
        const SyncExecutionResult res = dlg.executionResult();
        emit statusMessageRequested(tr("Synchronization finished: %1 copied, %2 deleted, %3 errors")
                                        .arg(res.copiedCount)
                                        .arg(res.deletedCount)
                                        .arg(res.errors.size()));
        startComparison();
    }
}

void FolderCompareWidget::exportHtmlReport() {
    FolderEntry *root = m_model->rootEntry();
    if (!root) {
        return;
    }
    const QString outPath = QFileDialog::getSaveFileName(
        this,
        tr("Export Folder Comparison Report"),
        QDir(QDir::homePath()).filePath(QStringLiteral("comparito-folders-report.html")),
        tr("HTML Report (*.html)"));
    if (outPath.isEmpty()) {
        return;
    }
    const QByteArray html = HtmlReportGenerator::generateFolderDiffHtml(root, leftRoot(), rightRoot()).toUtf8();
    QSaveFile out(outPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(html) != html.size() || !out.commit()) {
        QMessageBox::warning(this, tr("Export error"),
                             tr("Could not write report to '%1':\n%2").arg(outPath, out.errorString()));
        return;
    }
    emit statusMessageRequested(tr("Report exported: %1").arg(outPath));
}

} // namespace comparito
