#include "ui/FileCompareWidget.h"

#include "ui/DiffViewerWidget.h"

#include <QCompleter>
#include <QDir>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace comparito {

FileCompareWidget::FileCompareWidget(QWidget *parent)
    : QWidget(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    auto *fsModel = new QFileSystemModel(this);
    fsModel->setRootPath(QDir::homePath());

    auto *topLayout = new QHBoxLayout();

    m_leftEdit = new QLineEdit(this);
    m_leftEdit->setPlaceholderText(QStringLiteral("Archivo izquierdo..."));
    m_leftEdit->setCompleter(new QCompleter(fsModel, m_leftEdit));

    auto *leftBrowseBtn = new QToolButton(this);
    leftBrowseBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-open")));
    leftBrowseBtn->setToolTip(QStringLiteral("Seleccionar archivo izquierdo"));

    auto *swapBtn = new QToolButton(this);
    swapBtn->setText(QStringLiteral("⇄"));
    swapBtn->setToolTip(QStringLiteral("Intercambiar archivos"));

    m_rightEdit = new QLineEdit(this);
    m_rightEdit->setPlaceholderText(QStringLiteral("Archivo derecho..."));
    m_rightEdit->setCompleter(new QCompleter(fsModel, m_rightEdit));

    auto *rightBrowseBtn = new QToolButton(this);
    rightBrowseBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-open")));
    rightBrowseBtn->setToolTip(QStringLiteral("Seleccionar archivo derecho"));

    m_compareBtn = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")),
                                   QStringLiteral("Comparar"), this);

    topLayout->addWidget(new QLabel(QStringLiteral("Izquierda:"), this));
    topLayout->addWidget(m_leftEdit, 1);
    topLayout->addWidget(leftBrowseBtn);
    topLayout->addWidget(swapBtn);
    topLayout->addWidget(new QLabel(QStringLiteral("Derecha:"), this));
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
    connect(m_leftEdit, &QLineEdit::returnPressed, this, &FileCompareWidget::compareNow);
    connect(m_rightEdit, &QLineEdit::returnPressed, this, &FileCompareWidget::compareNow);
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
        m_diffViewer->clearView(QStringLiteral("Selecciona dos archivos para comparar."));
        return;
    }
    m_diffViewer->compareFiles(left, right);
}

void FileCompareWidget::navigateNextDiff() {
    m_diffViewer->navigateNextDiff();
}

void FileCompareWidget::navigatePreviousDiff() {
    m_diffViewer->navigatePreviousDiff();
}

void FileCompareWidget::browseLeftFile() {
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Seleccionar archivo izquierdo"),
                                                      m_leftEdit->text().isEmpty() ? QDir::homePath() : m_leftEdit->text());
    if (!path.isEmpty()) {
        m_leftEdit->setText(path);
    }
}

void FileCompareWidget::browseRightFile() {
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Seleccionar archivo derecho"),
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
