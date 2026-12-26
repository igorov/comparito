#pragma once

#include <QSortFilterProxyModel>
#include <QString>

namespace comparito {

class FolderFilterProxyModel : public QSortFilterProxyModel {
    Q_OBJECT

public:
    explicit FolderFilterProxyModel(QObject *parent = nullptr);

    void setShowModified(bool show);
    void setShowLeftOnly(bool show);
    void setShowRightOnly(bool show);
    void setShowIdentical(bool show);
    void setSearchText(const QString &text);

    bool showModified() const { return m_showModified; }
    bool showLeftOnly() const { return m_showLeftOnly; }
    bool showRightOnly() const { return m_showRightOnly; }
    bool showIdentical() const { return m_showIdentical; }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    bool m_showModified = true;
    bool m_showLeftOnly = true;
    bool m_showRightOnly = true;
    bool m_showIdentical = true;
    QString m_searchText;
};

} // namespace comparito
