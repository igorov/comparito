#pragma once

#include "core/FolderEntry.h"

#include <QAbstractItemModel>
#include <QMimeDatabase>

#include <memory>

namespace comparito {

class FolderTreeModel : public QAbstractItemModel {
    Q_OBJECT

public:
    enum Column {
        ColLeftName = 0,
        ColLeftSize,
        ColLeftModified,
        ColStatus,
        ColRightName,
        ColRightSize,
        ColRightModified,
        ColumnCount
    };

    explicit FolderTreeModel(QObject *parent = nullptr);

    void setRootEntry(std::unique_ptr<FolderEntry> root);
    void clear();
    void notifyEntryUpdated(FolderEntry *entry);

    FolderEntry *entryFromIndex(const QModelIndex &index) const;
    FolderEntry *rootEntry() const;

    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &child) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    static QString formatFileSize(qint64 bytes);
    static QString statusText(const FolderEntry *entry);
    static QString statusSymbol(const FolderEntry *entry);

private:
    QIcon iconForEntry(const FolderEntry *entry) const;
    QColor backgroundForStatus(const FolderEntry *entry, int column) const;

    std::unique_ptr<FolderEntry> m_root;
    QMimeDatabase m_mimeDb;
};

} // namespace comparito
