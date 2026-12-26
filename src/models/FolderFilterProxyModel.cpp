#include "models/FolderFilterProxyModel.h"

#include "models/FolderTreeModel.h"

namespace comparito {

FolderFilterProxyModel::FolderFilterProxyModel(QObject *parent)
    : QSortFilterProxyModel(parent) {
    setRecursiveFilteringEnabled(true);
}

void FolderFilterProxyModel::setShowModified(bool show) {
    m_showModified = show;
    invalidateFilter();
}

void FolderFilterProxyModel::setShowLeftOnly(bool show) {
    m_showLeftOnly = show;
    invalidateFilter();
}

void FolderFilterProxyModel::setShowRightOnly(bool show) {
    m_showRightOnly = show;
    invalidateFilter();
}

void FolderFilterProxyModel::setShowIdentical(bool show) {
    m_showIdentical = show;
    invalidateFilter();
}

void FolderFilterProxyModel::setSearchText(const QString &text) {
    m_searchText = text.trimmed();
    invalidateFilter();
}

bool FolderFilterProxyModel::filterAcceptsRow(int sourceRow,
                                              const QModelIndex &sourceParent) const {
    auto *treeModel = qobject_cast<FolderTreeModel *>(sourceModel());
    if (!treeModel) {
        return true;
    }

    const QModelIndex idx = treeModel->index(sourceRow, 0, sourceParent);
    const FolderEntry *entry = treeModel->entryFromIndex(idx);
    if (!entry) {
        return false;
    }

    if (!m_searchText.isEmpty()) {
        const bool matchName = entry->name.contains(m_searchText, Qt::CaseInsensitive);
        const bool matchPath = entry->relativePath.contains(m_searchText, Qt::CaseInsensitive);
        if (!matchName && !matchPath) {
            return false;
        }
    }

    switch (entry->status) {
    case CompareStatus::Identical:
        return m_showIdentical;
    case CompareStatus::Modified:
        return m_showModified;
    case CompareStatus::LeftOnly:
        return m_showLeftOnly;
    case CompareStatus::RightOnly:
        return m_showRightOnly;
    case CompareStatus::TypeMismatch:
    case CompareStatus::Error:
        return m_showModified;
    }

    return true;
}

} // namespace comparito
