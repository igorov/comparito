#include "ui/FileCompareWidget.h"

#include "ui/DiffViewerWidget.h"
#include "ui/PathHistoryCombo.h"

#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace comparito {

FileCompareWidget::FileCompareWidget(QWidget *parent)
    : QWidget(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    auto *topLayout = new QHBoxLayout();

    m_leftEdit = new PathHistoryCombo(QStringLiteral("history/fileLeft"),
                                      PathHistoryCombo::PathKind::Files, this);
    m_leftEdit->setPlaceholderText(tr("Left file... (or drop two files here)"));

    auto *leftBrowseBtn = new QToolButton(this);
    leftBrowseBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-open")));
    leftBrowseBtn->setToolTip(tr("Select left file"));

    auto *swapBtn = new QToolButton(this);
    swapBtn->setText(QStringLiteral("⇄"));
    swapBtn->setToolTip(tr("Swap files"));

    m_rightEdit = new PathHistoryCombo(QStringLiteral("history/fileRight"),
                                       PathHistoryCombo::PathKind::Files, this);
    m_rightEdit->setPlaceholderText(tr("Right file..."));

    auto *rightBrowseBtn = new QToolButton(this);
    rightBrowseBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-open")));
    rightBrowseBtn->setToolTip(tr("Select right file"));

    m_compareBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")),
                                   tr("Compare"), this);

    topLayout->addWidget(new QLabel(tr("Left:"), this));
    topLayout->addWidget(m_leftEdit, 1);
    topLayout->addWidget(leftBrowseBtn);
    topLayout->addWidget(swapBtn);
    topLayout->addWidget(new QLabel(tr("Right:"), this));
    topLayout->addWidget(m_rightEdit, 1);
    topLayout->addWidget(rightBrowseBtn);
    topLayout->addWidget(m_compareBtn);
    layout->addLayout(topLayout);

    m_diffViewer = new DiffViewerWidget(this);
    layout->addWidget(m_diffViewer, 1);

    connect(leftBrowseBtn, &QToolButton::clicked, this, &FileCompareWidget::browseLeftFile);
    connect(rightBrowseBtn, &QToolButton::clicked, this, &FileCompareWidget::browseRightFile);
    connect(swapBtn, &QToolButton::clicked, this, &FileCompareWidget::swapFiles);
    connect(m_compareBtn, &QPushButton::clicked, this, &FileCompareWidget::compareNow);
    connect(m_leftEdit, &PathHistoryCombo::returnPressed, this, &FileCompareWidget::compareNow);
    connect(m_rightEdit, &PathHistoryCombo::returnPressed, this, &FileCompareWidget::compareNow);
    connect(m_leftEdit, &PathHistoryCombo::pathsDropped, this, [this](const QStringList &p) {
        onPathsDropped(true, p);
    });
    connect(m_rightEdit, &PathHistoryCombo::pathsDropped, this, [this](const QStringList &p) {
        onPathsDropped(false, p);
    });
    connect(m_diffViewer, &DiffViewerWidget::externalFilePairDropped,
            this, [this](const QString &l, const QString &r) {
                m_leftEdit->setText(l);
                m_rightEdit->setText(r);
            });
}

void FileCompareWidget::setFiles(const QString &leftPath, const QString &rightPath, bool autoCompare) {
    m_leftEdit->setText(leftPath);
    m_rightEdit->setText(rightPath);
    if (autoCompare) {
        compareNow();
    }
}

void FileCompareWidget::compareNow() {
    const QString left = m_leftEdit->text().trimmed();
    const QString right = m_rightEdit->text().trimmed();
    if (left.isEmpty() && right.isEmpty()) {
        m_diffViewer->clearView(tr("Select two files to compare, or drag & drop them here."));
        return;
    }
    if (m_diffViewer->compareFiles(left, right)) {
        if (!left.isEmpty()) {
            m_leftEdit->addToHistory(left);
        }
        if (!right.isEmpty()) {
            m_rightEdit->addToHistory(right);
        }
        emit comparisonStarted(left, right);
    }
}

void FileCompareWidget::onPathsDropped(bool leftSide, const QStringList &paths) {
    if (paths.size() >= 2) {
        m_leftEdit->setText(paths.at(0));
        m_rightEdit->setText(paths.at(1));
        compareNow();
        return;
    }
    if (paths.isEmpty()) {
        return;
    }
    (leftSide ? m_leftEdit : m_rightEdit)->setText(paths.first());
    if (!m_leftEdit->text().trimmed().isEmpty() && !m_rightEdit->text().trimmed().isEmpty()) {
        compareNow();
    }
}

void FileCompareWidget::navigateNextDiff() {
    m_diffViewer->navigateNextDiff();
}

void FileCompareWidget::navigatePreviousDiff() {
    m_diffViewer->navigatePreviousDiff();
}

void FileCompareWidget::browseLeftFile() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Select left file"),
                                                      m_leftEdit->text().isEmpty() ? QDir::homePath() : m_leftEdit->text());
    if (!path.isEmpty()) {
        m_leftEdit->setText(path);
    }
}

void FileCompareWidget::browseRightFile() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Select right file"),
                                                      m_rightEdit->text().isEmpty() ? QDir::homePath() : m_rightEdit->text());
    if (!path.isEmpty()) {
        m_rightEdit->setText(path);
    }
}

void FileCompareWidget::swapFiles() {
    const QString left = m_leftEdit->text();
    m_leftEdit->setText(m_rightEdit->text());
    m_rightEdit->setText(left);
    compareNow();
}

} // namespace comparito
