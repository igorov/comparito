#include "ui/PathHistoryCombo.h"

#include <QCompleter>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileSystemModel>
#include <QLineEdit>
#include <QMimeData>
#include <QSettings>
#include <QUrl>

namespace comparito {

PathHistoryCombo::PathHistoryCombo(const QString &settingsKey, PathKind kind, QWidget *parent)
    : QComboBox(parent),
      m_settingsKey(settingsKey),
      m_kind(kind) {
    setEditable(true);
    setInsertPolicy(QComboBox::NoInsert);
    setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    setMinimumContentsLength(14);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAcceptDrops(true);
    if (lineEdit()) {
        lineEdit()->setAcceptDrops(false); // let the combo handle drops as paths
        lineEdit()->setClearButtonEnabled(true);
        connect(lineEdit(), &QLineEdit::returnPressed, this, &PathHistoryCombo::returnPressed);
    }

    auto *fsModel = new QFileSystemModel(this);
    if (m_kind == PathKind::Folders) {
        fsModel->setFilter(QDir::AllDirs | QDir::NoDotAndDotDot);
    } else {
        fsModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot);
    }
    fsModel->setRootPath(QDir::homePath());
    auto *completer = new QCompleter(fsModel, this);
    completer->setCaseSensitivity(Qt::CaseSensitive);
    setCompleter(completer);

    loadHistory();
    setCurrentIndex(-1);
    if (lineEdit()) {
        lineEdit()->clear();
    }

    setToolTip(tr("Type a path, pick a recent one, or drag & drop it here"));
}

QString PathHistoryCombo::text() const {
    return currentText();
}

void PathHistoryCombo::setText(const QString &path) {
    setEditText(path);
}

void PathHistoryCombo::setPlaceholderText(const QString &text) {
    if (lineEdit()) {
        lineEdit()->setPlaceholderText(text);
    }
}

void PathHistoryCombo::loadHistory() {
    QSettings settings;
    const QStringList hist = settings.value(m_settingsKey).toStringList();
    blockSignals(true);
    clear();
    for (const QString &p : hist) {
        if (!p.trimmed().isEmpty()) {
            addItem(p);
        }
    }
    blockSignals(false);
}

void PathHistoryCombo::saveHistory() const {
    QStringList hist;
    for (int i = 0; i < count() && i < kMaxHistory; ++i) {
        hist.append(itemText(i));
    }
    QSettings settings;
    settings.setValue(m_settingsKey, hist);
}

void PathHistoryCombo::addToHistory(const QString &rawPath) {
    const QString path = rawPath.trimmed();
    if (path.isEmpty()) {
        return;
    }
    blockSignals(true);
    const int existing = findText(path);
    if (existing >= 0) {
        removeItem(existing);
    }
    insertItem(0, path);
    while (count() > kMaxHistory) {
        removeItem(count() - 1);
    }
    setCurrentIndex(0);
    setEditText(path);
    blockSignals(false);
    saveHistory();
}

void PathHistoryCombo::clearHistory() {
    const QString current = text();
    blockSignals(true);
    clear();
    setEditText(current);
    blockSignals(false);
    saveHistory();
}

QStringList PathHistoryCombo::localPathsFromMime(const QMimeData *mime) {
    QStringList out;
    if (!mime) {
        return out;
    }
    if (mime->hasUrls()) {
        for (const QUrl &u : mime->urls()) {
            if (u.isLocalFile()) {
                out.append(QDir::cleanPath(u.toLocalFile()));
            }
        }
    } else if (mime->hasText()) {
        const QString t = mime->text().trimmed();
        if (t.startsWith(QLatin1String("file://"))) {
            out.append(QDir::cleanPath(QUrl(t).toLocalFile()));
        } else if (QDir::isAbsolutePath(t)) {
            out.append(QDir::cleanPath(t));
        }
    }
    return out;
}

void PathHistoryCombo::dragEnterEvent(QDragEnterEvent *event) {
    if (!localPathsFromMime(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        return;
    }
    QComboBox::dragEnterEvent(event);
}

void PathHistoryCombo::dragMoveEvent(QDragMoveEvent *event) {
    if (!localPathsFromMime(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        return;
    }
    QComboBox::dragMoveEvent(event);
}

void PathHistoryCombo::dropEvent(QDropEvent *event) {
    const QStringList paths = localPathsFromMime(event->mimeData());
    if (paths.isEmpty()) {
        QComboBox::dropEvent(event);
        return;
    }
    setText(paths.first());
    event->acceptProposedAction();
    emit pathsDropped(paths);
}

} // namespace comparito
