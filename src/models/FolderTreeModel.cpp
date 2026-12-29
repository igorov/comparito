#include "models/FolderTreeModel.h"

#include <QApplication>
#include <QColor>
#include <QFont>
#include <QIcon>
#include <QPalette>

namespace comparito {

FolderTreeModel::FolderTreeModel(QObject *parent)
    : QAbstractItemModel(parent) {}

void FolderTreeModel::setRootEntry(std::unique_ptr<FolderEntry> root) {
    beginResetModel();
    m_root = std::move(root);
    endResetModel();
}

void FolderTreeModel::clear() {
    beginResetModel();
    m_root.reset();
    endResetModel();
}

void FolderTreeModel::notifyEntryUpdated(FolderEntry *entry) {
    if (!m_root || !entry) {
        return;
    }
    FolderEntry *cur = entry;
    while (cur && cur != m_root.get()) {
        const int row = cur->rowInParent();
        if (row >= 0) {
            const QModelIndex leftIdx = createIndex(row, 0, cur);
            const QModelIndex rightIdx = createIndex(row, ColumnCount - 1, cur);
            emit dataChanged(leftIdx, rightIdx);
        }
        cur = cur->parent;
    }
}

FolderEntry *FolderTreeModel::entryFromIndex(const QModelIndex &index) const {
    if (!index.isValid()) {
        return nullptr;
    }
    return static_cast<FolderEntry *>(index.internalPointer());
}

FolderEntry *FolderTreeModel::rootEntry() const {
    return m_root.get();
}

QModelIndex FolderTreeModel::index(int row, int column, const QModelIndex &parent) const {
    if (!m_root || !hasIndex(row, column, parent)) {
        return {};
    }
    FolderEntry *parentEntry = parent.isValid() ? entryFromIndex(parent) : m_root.get();
    if (!parentEntry || row < 0 || static_cast<size_t>(row) >= parentEntry->children.size()) {
        return {};
    }
    return createIndex(row, column, parentEntry->children[static_cast<size_t>(row)].get());
}

QModelIndex FolderTreeModel::parent(const QModelIndex &child) const {
    if (!m_root || !child.isValid()) {
        return {};
    }
    FolderEntry *childEntry = entryFromIndex(child);
    if (!childEntry || !childEntry->parent || childEntry->parent == m_root.get()) {
        return {};
    }
    FolderEntry *parentEntry = childEntry->parent;
    return createIndex(parentEntry->rowInParent(), 0, parentEntry);
}

int FolderTreeModel::rowCount(const QModelIndex &parent) const {
    if (!m_root || parent.column() > 0) {
        return 0;
    }
    FolderEntry *parentEntry = parent.isValid() ? entryFromIndex(parent) : m_root.get();
    return parentEntry ? static_cast<int>(parentEntry->children.size()) : 0;
}

int FolderTreeModel::columnCount(const QModelIndex &) const {
    return ColumnCount;
}

QString FolderTreeModel::formatFileSize(qint64 bytes) {
    if (bytes < 1024) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    constexpr double kKiB = 1024.0;
    constexpr double kMiB = kKiB * 1024.0;
    constexpr double kGiB = kMiB * 1024.0;
    if (bytes < kMiB) {
        return QStringLiteral("%1 KiB").arg(static_cast<double>(bytes) / kKiB, 0, 'f', 1);
    }
    if (bytes < kGiB) {
        return QStringLiteral("%1 MiB").arg(static_cast<double>(bytes) / kMiB, 0, 'f', 1);
    }
    return QStringLiteral("%1 GiB").arg(static_cast<double>(bytes) / kGiB, 0, 'f', 2);
}

QString FolderTreeModel::statusText(const FolderEntry *entry) {
    if (!entry) {
        return {};
    }
    if (entry->kind == EntryKind::Directory) {
        if (entry->status == CompareStatus::LeftOnly) {
            return tr("Left only");
        }
        if (entry->status == CompareStatus::RightOnly) {
            return tr("Right only");
        }
        const int diffs = entry->totalDiffCount();
        if (diffs == 0) {
            return tr("Identical");
        }
        return diffs == 1
                   ? tr("1 different")
                   : tr("%1 different").arg(diffs);
    }

    switch (entry->status) {
    case CompareStatus::Identical:
        return tr("Identical");
    case CompareStatus::Modified:
        return tr("Modified");
    case CompareStatus::LeftOnly:
        return tr("Left only");
    case CompareStatus::RightOnly:
        return tr("Right only");
    case CompareStatus::TypeMismatch:
        return tr("Type mismatch");
    case CompareStatus::Error:
        return tr("Error");
    }
    return {};
}

QString FolderTreeModel::statusSymbol(const FolderEntry *entry) {
    if (!entry) {
        return {};
    }
    if (entry->kind == EntryKind::Directory) {
        if (entry->status == CompareStatus::LeftOnly) {
            return QStringLiteral("←");
        }
        if (entry->status == CompareStatus::RightOnly) {
            return QStringLiteral("→");
        }
        const int diffs = entry->totalDiffCount();
        if (diffs == 0) {
            return QStringLiteral("=");
        }
        return QStringLiteral("≠ %1").arg(diffs);
    }

    switch (entry->status) {
    case CompareStatus::Identical:
        return QStringLiteral("=");
    case CompareStatus::Modified:
        return QStringLiteral("≠");
    case CompareStatus::LeftOnly:
        return QStringLiteral("←");
    case CompareStatus::RightOnly:
        return QStringLiteral("→");
    case CompareStatus::TypeMismatch:
    case CompareStatus::Error:
        return QStringLiteral("!");
    }
    return {};
}

QIcon FolderTreeModel::iconForEntry(const FolderEntry *entry) const {
    if (!entry) {
        return {};
    }
    if (entry->kind == EntryKind::Directory) {
        return QIcon::fromTheme(QStringLiteral("folder"));
    }
    if (entry->kind == EntryKind::Symlink) {
        return QIcon::fromTheme(QStringLiteral("emblem-symbolic-link"));
    }
    const QMimeType mime = m_mimeDb.mimeTypeForFile(entry->name, QMimeDatabase::MatchExtension);
    QIcon icon = QIcon::fromTheme(mime.iconName());
    if (icon.isNull()) {
        icon = QIcon::fromTheme(QStringLiteral("text-x-generic"));
    }
    return icon;
}

QColor FolderTreeModel::backgroundForStatus(const FolderEntry *entry, int column) const {
    const bool isDark = QApplication::palette().color(QPalette::Base).lightness() < 128;
    const bool isLeftCol = (column == ColLeftName || column == ColLeftSize || column == ColLeftModified);
    const bool isRightCol = (column == ColRightName || column == ColRightSize || column == ColRightModified);

    // Lado vacio (archivo o carpeta ausente en ese panel) -> fondo neutro sutil tipo Beyond Compare
    if ((isLeftCol && !entry->leftExists) || (isRightCol && !entry->rightExists)) {
        return isDark ? QColor(42, 46, 52, 160) : QColor(232, 235, 240, 210);
    }

    switch (entry->status) {
    case CompareStatus::Modified:
        return isDark ? QColor(88, 68, 22, 115) : QColor(255, 240, 190, 155);
    case CompareStatus::LeftOnly:
        return isDark ? QColor(94, 34, 38, 120) : QColor(255, 218, 218, 165);
    case CompareStatus::RightOnly:
        return isDark ? QColor(28, 82, 46, 120) : QColor(214, 246, 218, 165);
    case CompareStatus::TypeMismatch:
    case CompareStatus::Error:
        return isDark ? QColor(110, 30, 80, 120) : QColor(248, 212, 236, 160);
    case CompareStatus::Identical:
        break;
    }
    return {};
}

QVariant FolderTreeModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid()) {
        return {};
    }
    const FolderEntry *entry = entryFromIndex(index);
    if (!entry) {
        return {};
    }

    const int col = index.column();

    if (role == Qt::DisplayRole) {
        switch (col) {
        case ColLeftName:
            return entry->leftExists ? entry->name : QString();
        case ColLeftSize:
            return (entry->leftExists && entry->leftKind == EntryKind::File)
                       ? formatFileSize(entry->leftSize)
                       : QString();
        case ColLeftModified:
            return (entry->leftExists && entry->leftModified.isValid())
                       ? entry->leftModified.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                       : QString();
        case ColStatus:
            return statusSymbol(entry);
        case ColRightName:
            return entry->rightExists ? entry->name : QString();
        case ColRightSize:
            return (entry->rightExists && entry->rightKind == EntryKind::File)
                       ? formatFileSize(entry->rightSize)
                       : QString();
        case ColRightModified:
            return (entry->rightExists && entry->rightModified.isValid())
                       ? entry->rightModified.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                       : QString();
        }
    } else if (role == Qt::DecorationRole) {
        if (col == ColLeftName && entry->leftExists) {
            return iconForEntry(entry);
        }
        if (col == ColRightName && entry->rightExists) {
            return iconForEntry(entry);
        }
    } else if (role == Qt::BackgroundRole) {
        const QColor bg = backgroundForStatus(entry, col);
        if (bg.isValid()) {
            return bg;
        }
    } else if (role == Qt::FontRole && col == ColStatus) {
        QFont f = QApplication::font();
        f.setBold(true);
        return f;
    } else if (role == Qt::TextAlignmentRole) {
        if (col == ColLeftSize || col == ColRightSize) {
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        }
        if (col == ColStatus) {
            return static_cast<int>(Qt::AlignCenter);
        }
    } else if (role == Qt::ToolTipRole) {
        if (!entry->errorMessage.isEmpty()) {
            return entry->errorMessage;
        }
        return QStringLiteral("%1 — %2").arg(entry->relativePath, statusText(entry));
    }

    return {};
}

QVariant FolderTreeModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return {};
    }
    switch (section) {
    case ColLeftName:
        return tr("Name (Left)");
    case ColLeftSize:
        return tr("Size");
    case ColLeftModified:
        return tr("Modified");
    case ColStatus:
        return tr("Status");
    case ColRightName:
        return tr("Name (Right)");
    case ColRightSize:
        return tr("Size");
    case ColRightModified:
        return tr("Modified");
    }
    return {};
}

} // namespace comparito
