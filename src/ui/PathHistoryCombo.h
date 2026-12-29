#pragma once

#include <QComboBox>
#include <QString>
#include <QStringList>

namespace comparito {

// Editable path selector with persistent history (QSettings), filesystem
// autocompletion and drag & drop of files/folders from Dolphin or Explorer.
class PathHistoryCombo : public QComboBox {
    Q_OBJECT

public:
    enum class PathKind {
        Files,
        Folders,
        FoldersOrArchives
    };

    PathHistoryCombo(const QString &settingsKey, PathKind kind, QWidget *parent = nullptr);

    QString text() const;
    void setText(const QString &path);
    void setPlaceholderText(const QString &text);
    void addToHistory(const QString &path);
    void clearHistory();

    static constexpr int kMaxHistory = 15;

signals:
    void returnPressed();
    void pathsDropped(const QStringList &localPaths);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void loadHistory();
    void saveHistory() const;
    static QStringList localPathsFromMime(const QMimeData *mime);

    QString m_settingsKey;
    PathKind m_kind;
};

} // namespace comparito
