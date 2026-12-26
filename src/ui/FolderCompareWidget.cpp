#include "ui/FolderCompareWidget.h"

#include "models/FolderFilterProxyModel.h"
#include "models/FolderTreeModel.h"
#include "ui/DiffViewerWidget.h"

#include <QApplication>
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

    auto *fsModel = new QFileSystemModel(this);
    fsModel->setFilter(QDir::AllDirs | QDir::NoDotAndDotDot);
    fsModel->setRootPath(QDir::homePath());

    m_leftEdit = new QLineEdit(this);
    m_leftEdit->setMinimumWidth(80);
    m_leftEdit->setPlaceholderText(QStringLiteral("Carpeta izquierda..."));
    m_leftEdit->setCompleter(new QCompleter(fsModel, m_leftEdit));

    auto *leftBrowseBtn = new QToolButton(this);
    leftBrowseBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-open-folder")));
    leftBrowseBtn->setToolTip(QStringLiteral("Seleccionar carpeta izquierda"));

    auto *swapBtn = new QToolButton(this);
    swapBtn->setIcon(QIcon::fromTheme(QStringLiteral("object-flip-horizontal"),
                                        QIcon::fromTheme(QStringLiteral("view-refresh"))));
    swapBtn->setText(QStringLiteral("⇄"));
    swapBtn->setToolTip(QStringLiteral("Intercambiar carpetas"));

    m_rightEdit = new QLineEdit(this);
    m_rightEdit->setMinimumWidth(80);
    m_rightEdit->setPlaceholderText(QStringLiteral("Carpeta derecha..."));
    m_rightEdit->setCompleter(new QCompleter(fsModel, m_rightEdit));

    auto *rightBrowseBtn = new QToolButton(this);
    rightBrowseBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-open-folder")));
    rightBrowseBtn->setToolTip(QStringLiteral("Seleccionar carpeta derecha"));

    m_modeCombo = new QComboBox(this);
    m_modeCombo->addItem(QStringLiteral("Byte a byte"));
    m_modeCombo->addItem(QStringLiteral("Tamaño + fecha"));
    m_modeCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_modeCombo->setMinimumContentsLength(12);
    m_modeCombo->setToolTip(QStringLiteral("Criterio de comparación de archivos (Byte a byte / Rápido: tamaño + fecha)"));

    m_compareBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")),
                                   QStringLiteral("Comparar"), this);
    m_compareBtn->setDefault(true);

    pathLayout->addWidget(new QLabel(QStringLiteral("Izquierda:"), this));
    pathLayout->addWidget(m_leftEdit, 1);
    pathLayout->addWidget(leftBrowseBtn);
    pathLayout->addWidget(swapBtn);
    pathLayout->addWidget(new QLabel(QStringLiteral("Derecha:"), this));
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

    m_filterModifiedBtn = makeFilterBtn(QStringLiteral("Modificados (0)"), true);
    m_filterLeftOnlyBtn = makeFilterBtn(QStringLiteral("Solo Izq. (0)"), true);
    m_filterRightOnlyBtn = makeFilterBtn(QStringLiteral("Solo Der. (0)"), true);
    m_filterIdenticalBtn = makeFilterBtn(QStringLiteral("Iguales (0)"), false);

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setMinimumWidth(100);
    m_searchEdit->setPlaceholderText(QStringLiteral("Filtrar... (Ctrl+F)"));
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
    m_ignoreEdit->setToolTip(QStringLiteral("Patrones glob separados por comas que se ignoran al comparar"));

    filterLayout->addWidget(m_filterModifiedBtn);
    filterLayout->addWidget(m_filterLeftOnlyBtn);
    filterLayout->addWidget(m_filterRightOnlyBtn);
    filterLayout->addWidget(m_filterIdenticalBtn);
    filterLayout->addSpacing(8);
    filterLayout->addWidget(m_searchEdit, 1);
    filterLayout->addWidget(new QLabel(QStringLiteral("Ignorar:"), this));
    filterLayout->addWidget(m_ignoreEdit);
    mainLayout->addLayout(filterLayout);

    // Barra de progreso durante escaneo
    auto *progressLayout = new QHBoxLayout();
    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 0);
    m_progressBar->setVisible(false);
    m_progressBar->setMaximumHeight(14);
    m_statusLabel = new QLabel(QStringLiteral("Elige dos carpetas para iniciar la comparación."), this);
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
    m_leftPaneHeader = new QLabel(QStringLiteral("Carpeta izquierda"), leftContainer);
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
    m_rightPaneHeader = new QLabel(QStringLiteral("Carpeta derecha"), rightContainer);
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

    m_splitter->addWidget(m_treesSplitter);
    m_splitter->addWidget(m_diffViewer);
    m_splitter->setSizes({340, 340});
    mainLayout->addWidget(m_splitter, 1);

    // Conexiones de controles superiores
    connect(leftBrowseBtn, &QToolButton::clicked, this, &FolderCompareWidget::browseLeftFolder);
    connect(rightBrowseBtn, &QToolButton::clicked, this, &FolderCompareWidget::browseRightFolder);
    connect(swapBtn, &QToolButton::clicked, this, &FolderCompareWidget::swapFolders);
    connect(m_compareBtn, &QPushButton::clicked, this, &FolderCompareWidget::onCompareOrCancelClicked);

    connect(m_leftEdit, &QLineEdit::returnPressed, this, &FolderCompareWidget::startComparison);
    connect(m_rightEdit, &QLineEdit::returnPressed, this, &FolderCompareWidget::startComparison);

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
    m_leftPaneHeader->setText(left.isEmpty() ? QStringLiteral("Carpeta izquierda") : left);
    m_leftPaneHeader->setToolTip(left);
    m_rightPaneHeader->setText(right.isEmpty() ? QStringLiteral("Carpeta derecha") : right);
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
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Seleccionar carpeta izquierda"), startDir);
    if (!dir.isEmpty()) {
        m_leftEdit->setText(dir);
        updatePaneHeaders();
    }
}

void FolderCompareWidget::browseRightFolder() {
    const QString startDir = m_rightEdit->text().isEmpty() ? QDir::homePath() : m_rightEdit->text();
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Seleccionar carpeta derecha"), startDir);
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
    if (busy) {
        m_compareBtn->setText(QStringLiteral("Cancelar"));
        m_compareBtn->setIcon(QIcon::fromTheme(QStringLiteral("process-stop")));
    } else {
        m_compareBtn->setText(QStringLiteral("Comparar"));
        m_compareBtn->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    }
}

void FolderCompareWidget::startComparison() {
    if (m_isBusy) {
        return;
    }

    const QString left = leftRoot();
    const QString right = rightRoot();

    if (left.isEmpty() || right.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Comparito"),
                                 QStringLiteral("Selecciona ambas carpetas antes de comparar."));
        return;
    }

    updatePaneHeaders();

    QSettings settings;
    settings.setValue(QStringLiteral("folder/lastLeft"), left);
    settings.setValue(QStringLiteral("folder/lastRight"), right);
    settings.setValue(QStringLiteral("folder/ignorePatterns"), m_ignoreEdit->text().trimmed());

    m_diffViewer->clearView(QStringLiteral("Escaneando carpetas..."));
    m_model->clear();
    setBusy(true);
    m_statusLabel->setText(QStringLiteral("Escaneando..."));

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
    m_statusLabel->setText(QStringLiteral("Analizados %1 elementos — %2").arg(scanned).arg(relativePath));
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
        QMessageBox::warning(this, QStringLiteral("Error al comparar carpetas"), m_pendingResult.errorMessage);
        return;
    }

    m_model->setRootEntry(std::move(m_pendingResult.root));

    m_syncingExpand = true;
    m_leftTreeView->expandToDepth(1);
    m_rightTreeView->expandToDepth(1);
    m_syncingExpand = false;

    updateFilterBadges();

    FolderEntry *root = m_model->rootEntry();
    if (root) {
        const QString summary = m_pendingResult.cancelled
                                    ? QStringLiteral("Comparación cancelada (resultados parciales): %1 diferentes, %2 iguales")
                                          .arg(root->totalDiffCount())
                                          .arg(root->identicalCount)
                                    : QStringLiteral("Listo: %1 modificados, %2 solo izq., %3 solo der., %4 iguales")
                                          .arg(root->modifiedCount)
                                          .arg(root->leftOnlyCount)
                                          .arg(root->rightOnlyCount)
                                          .arg(root->identicalCount);
        m_statusLabel->setText(summary);
        emit statusMessageRequested(summary);
    }

    m_diffViewer->clearView(QStringLiteral("Haz clic en un archivo de cualquiera de los dos paneles para ver qué cambió."));
}

void FolderCompareWidget::updateFilterBadges() {
    FolderEntry *root = m_model->rootEntry();
    if (!root) {
        m_filterModifiedBtn->setText(QStringLiteral("Modificados (0)"));
        m_filterLeftOnlyBtn->setText(QStringLiteral("Solo Izq. (0)"));
        m_filterRightOnlyBtn->setText(QStringLiteral("Solo Der. (0)"));
        m_filterIdenticalBtn->setText(QStringLiteral("Iguales (0)"));
        return;
    }
    m_filterModifiedBtn->setText(QStringLiteral("Modificados (%1)").arg(root->modifiedCount));
    m_filterLeftOnlyBtn->setText(QStringLiteral("Solo Izq. (%1)").arg(root->leftOnlyCount));
    m_filterRightOnlyBtn->setText(QStringLiteral("Solo Der. (%1)").arg(root->rightOnlyCount));
    m_filterIdenticalBtn->setText(QStringLiteral("Iguales (%1)").arg(root->identicalCount));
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

void FolderCompareWidget::showEntryDetail(FolderEntry *entry) {
    if (!entry) {
        return;
    }
    if (entry->kind == EntryKind::Directory) {
        m_diffViewer->clearView(
            QStringLiteral("Carpeta: %1\n%2 modificados, %3 solo izquierda, %4 solo derecha, %5 iguales")
                .arg(entry->relativePath)
                .arg(entry->modifiedCount)
                .arg(entry->leftOnlyCount)
                .arg(entry->rightOnlyCount)
                .arg(entry->identicalCount));
        return;
    }
    if (entry->status == CompareStatus::TypeMismatch) {
        m_diffViewer->clearView(
            QStringLiteral("Conflicto de tipo en '%1': un lado es archivo y el otro es carpeta o enlace.")
                .arg(entry->relativePath));
        return;
    }
    m_diffViewer->compareFiles(entry->leftPath, entry->rightPath);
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
    emit openFileInNewTabRequested(entry->leftPath, entry->rightPath, entry->name);
}

void FolderCompareWidget::copyFileSide(FolderEntry *entry, bool leftToRight) {
    if (!entry || entry->kind != EntryKind::File) {
        return;
    }

    const QString srcPath = leftToRight ? entry->leftPath : entry->rightPath;
    const QString dstRoot = leftToRight ? rightRoot() : leftRoot();
    const QString dstPath = QDir(dstRoot).filePath(entry->relativePath);

    if (srcPath.isEmpty() || !QFile::exists(srcPath)) {
        return;
    }

    const bool overwriting = QFile::exists(dstPath);
    const QString question = overwriting
                                 ? QStringLiteral("¿Sobrescribir '%1' con la versión del otro lado?").arg(dstPath)
                                 : QStringLiteral("¿Copiar '%1' hacia '%2'?").arg(srcPath, dstPath);

    if (QMessageBox::question(this, QStringLiteral("Confirmar copia"), question) != QMessageBox::Yes) {
        return;
    }

    QFileInfo dstFi(dstPath);
    QDir().mkpath(dstFi.absolutePath());
    if (overwriting && !QFile::remove(dstPath)) {
        QMessageBox::warning(this, QStringLiteral("Error"),
                             QStringLiteral("No se pudo reemplazar el archivo destino:\n%1").arg(dstPath));
        return;
    }

    if (!QFile::copy(srcPath, dstPath)) {
        QMessageBox::warning(this, QStringLiteral("Error"),
                             QStringLiteral("No se pudo copiar '%1' a '%2'.").arg(srcPath, dstPath));
        return;
    }

    emit statusMessageRequested(QStringLiteral("Copiado: %1").arg(entry->relativePath));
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
                                          QStringLiteral("Abrir diff en pestaña nueva"));
        connect(openTabAct, &QAction::triggered, this, [this, entry]() {
            emit openFileInNewTabRequested(entry->leftPath, entry->rightPath, entry->name);
        });

        menu.addSeparator();

        if (entry->leftExists && entry->status != CompareStatus::Identical) {
            auto *copyR = menu.addAction(QIcon::fromTheme(QStringLiteral("go-next")),
                                         QStringLiteral("Copiar Izquierda → Derecha"));
            connect(copyR, &QAction::triggered, this, [this, entry]() {
                copyFileSide(entry, true);
            });
        }
        if (entry->rightExists && entry->status != CompareStatus::Identical) {
            auto *copyL = menu.addAction(QIcon::fromTheme(QStringLiteral("go-previous")),
                                         QStringLiteral("Copiar Derecha → Izquierda"));
            connect(copyL, &QAction::triggered, this, [this, entry]() {
                copyFileSide(entry, false);
            });
        }
        menu.addSeparator();
    }

    if (entry->leftExists) {
        auto *openLeft = menu.addAction(QIcon::fromTheme(QStringLiteral("document-open")),
                                        QStringLiteral("Abrir carpeta izquierda en gestor"));
        connect(openLeft, &QAction::triggered, this, [entry]() {
            const QString dir = entry->kind == EntryKind::Directory
                                    ? entry->leftPath
                                    : QFileInfo(entry->leftPath).absolutePath();
            QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
        });
    }
    if (entry->rightExists) {
        auto *openRight = menu.addAction(QIcon::fromTheme(QStringLiteral("document-open")),
                                         QStringLiteral("Abrir carpeta derecha en gestor"));
        connect(openRight, &QAction::triggered, this, [entry]() {
            const QString dir = entry->kind == EntryKind::Directory
                                    ? entry->rightPath
                                    : QFileInfo(entry->rightPath).absolutePath();
            QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
        });
    }

    auto *copyRelAct = menu.addAction(QIcon::fromTheme(QStringLiteral("edit-copy")),
                                      QStringLiteral("Copiar ruta relativa"));
    connect(copyRelAct, &QAction::triggered, this, [entry]() {
        QApplication::clipboard()->setText(entry->relativePath);
    });

    menu.exec(sourceTree->viewport()->mapToGlobal(pos));
}

} // namespace comparito
