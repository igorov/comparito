#include "ui/ImageDiffWidget.h"

#include "models/FolderTreeModel.h"

#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QImageReader>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSlider>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace comparito {

class ImageDiffWidget::ImageCanvas : public QWidget {
public:
    explicit ImageCanvas(QWidget *parent = nullptr)
        : QWidget(parent) {
        setMinimumSize(64, 64);
    }

    void setSingleImage(const QImage &img, double zoom) {
        m_mode = ViewMode::SideBySide;
        m_primary = img;
        m_secondary = QImage();
        m_zoom = zoom;
        updateCanvasSize();
    }

    void setComposite(ViewMode mode, const QImage &left, const QImage &right, double zoom, int sliderParam) {
        m_mode = mode;
        m_primary = left;
        m_secondary = right;
        m_zoom = zoom;
        m_param = sliderParam;
        updateCanvasSize();
    }

    std::function<void(int)> onWheelZoomDelta;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform, m_zoom < 1.0);

        // Checkerboard background for alpha transparency
        constexpr int kTile = 12;
        const QColor c1(210, 214, 220);
        const QColor c2(242, 244, 248);
        for (int y = 0; y < height(); y += kTile) {
            for (int x = 0; x < width(); x += kTile) {
                const bool odd = (((x / kTile) + (y / kTile)) & 1) != 0;
                p.fillRect(x, y, kTile, kTile, odd ? c1 : c2);
            }
        }

        const QSize baseSz = canvasLogicalSize();
        if (baseSz.isEmpty()) {
            return;
        }

        const int drawW = std::max(1, qRound(baseSz.width() * m_zoom));
        const int drawH = std::max(1, qRound(baseSz.height() * m_zoom));
        const int ox = std::max(0, (width() - drawW) / 2);
        const int oy = std::max(0, (height() - drawH) / 2);

        if (m_mode == ViewMode::SwipeCurtain) {
            const int splitPx = qRound(drawW * (std::clamp(m_param, 0, 100) / 100.0));
            if (!m_secondary.isNull()) {
                p.save();
                p.setClipRect(ox + splitPx, oy, drawW - splitPx, drawH);
                p.drawImage(QRect(ox, oy, qRound(m_secondary.width() * m_zoom),
                                  qRound(m_secondary.height() * m_zoom)),
                            m_secondary);
                p.restore();
            }
            if (!m_primary.isNull()) {
                p.save();
                p.setClipRect(ox, oy, splitPx, drawH);
                p.drawImage(QRect(ox, oy, qRound(m_primary.width() * m_zoom),
                                  qRound(m_primary.height() * m_zoom)),
                            m_primary);
                p.restore();
            }
            p.setPen(QPen(QColor(255, 30, 122), 2));
            p.drawLine(ox + splitPx, oy, ox + splitPx, oy + drawH);
        } else if (m_mode == ViewMode::AlphaBlend) {
            const double alpha = std::clamp(m_param, 0, 100) / 100.0;
            if (!m_primary.isNull()) {
                p.setOpacity(1.0 - alpha);
                p.drawImage(QRect(ox, oy, qRound(m_primary.width() * m_zoom),
                                  qRound(m_primary.height() * m_zoom)),
                            m_primary);
            }
            if (!m_secondary.isNull()) {
                p.setOpacity(alpha);
                p.drawImage(QRect(ox, oy, qRound(m_secondary.width() * m_zoom),
                                  qRound(m_secondary.height() * m_zoom)),
                            m_secondary);
            }
            p.setOpacity(1.0);
        } else {
            if (!m_primary.isNull()) {
                p.drawImage(QRect(ox, oy, qRound(m_primary.width() * m_zoom),
                                  qRound(m_primary.height() * m_zoom)),
                            m_primary);
            }
        }
    }

    void wheelEvent(QWheelEvent *event) override {
        if ((event->modifiers() & Qt::ControlModifier) && onWheelZoomDelta) {
            onWheelZoomDelta(event->angleDelta().y());
            event->accept();
            return;
        }
        QWidget::wheelEvent(event);
    }

private:
    QSize canvasLogicalSize() const {
        const int w = std::max(m_primary.width(), m_secondary.width());
        const int h = std::max(m_primary.height(), m_secondary.height());
        return QSize(w, h);
    }

    void updateCanvasSize() {
        const QSize base = canvasLogicalSize();
        if (base.isEmpty()) {
            setFixedSize(120, 120);
        } else {
            setFixedSize(std::max(1, qRound(base.width() * m_zoom)),
                         std::max(1, qRound(base.height() * m_zoom)));
        }
        update();
    }

    ViewMode m_mode = ViewMode::SideBySide;
    QImage m_primary;
    QImage m_secondary;
    double m_zoom = 1.0;
    int m_param = 50;
};

ImageDiffWidget::ImageDiffWidget(QWidget *parent)
    : QWidget(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 4, 6, 6);
    layout->setSpacing(6);

    auto *bar = new QHBoxLayout();

    m_infoLabel = new QLabel(this);
    m_infoLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_infoLabel->setMinimumWidth(0);

    m_modeCombo = new QComboBox(this);
    m_modeCombo->addItem(tr("Side by side"));
    m_modeCombo->addItem(tr("Swipe curtain"));
    m_modeCombo->addItem(tr("Alpha blend"));
    m_modeCombo->addItem(tr("Pixel diff map"));

    m_sliderLabel = new QLabel(tr("Split:"), this);
    m_paramSlider = new QSlider(Qt::Horizontal, this);
    m_paramSlider->setRange(0, 100);
    m_paramSlider->setValue(50);
    m_paramSlider->setFixedWidth(110);

    auto *zoomOutBtn = new QToolButton(this);
    zoomOutBtn->setText(QStringLiteral("−"));
    zoomOutBtn->setToolTip(tr("Zoom out"));

    m_zoomLabel = new QLabel(QStringLiteral("100%"), this);
    m_zoomLabel->setMinimumWidth(46);
    m_zoomLabel->setAlignment(Qt::AlignCenter);

    auto *zoomInBtn = new QToolButton(this);
    zoomInBtn->setText(QStringLiteral("+"));
    zoomInBtn->setToolTip(tr("Zoom in"));

    auto *zoom100Btn = new QToolButton(this);
    zoom100Btn->setText(QStringLiteral("1:1"));
    zoom100Btn->setToolTip(tr("Actual size (100%)"));

    auto *zoomFitBtn = new QToolButton(this);
    zoomFitBtn->setText(tr("Fit"));
    zoomFitBtn->setToolTip(tr("Fit image to view"));

    auto *hexBtn = new QToolButton(this);
    hexBtn->setText(tr("Hex view"));
    hexBtn->setToolTip(tr("Inspect raw binary bytes and SHA-256 checksums"));

    bar->addWidget(m_infoLabel, 1);
    bar->addWidget(m_modeCombo);
    bar->addWidget(m_sliderLabel);
    bar->addWidget(m_paramSlider);
    bar->addSpacing(6);
    bar->addWidget(zoomOutBtn);
    bar->addWidget(m_zoomLabel);
    bar->addWidget(zoomInBtn);
    bar->addWidget(zoom100Btn);
    bar->addWidget(zoomFitBtn);
    bar->addSpacing(6);
    bar->addWidget(hexBtn);
    layout->addLayout(bar);

    m_viewStack = new QStackedWidget(this);

    m_sideSplitter = new QSplitter(Qt::Horizontal, this);
    m_leftScroll = new QScrollArea(m_sideSplitter);
    m_leftScroll->setAlignment(Qt::AlignCenter);
    m_leftCanvas = new ImageCanvas(m_leftScroll);
    m_leftScroll->setWidget(m_leftCanvas);

    m_rightScroll = new QScrollArea(m_sideSplitter);
    m_rightScroll->setAlignment(Qt::AlignCenter);
    m_rightCanvas = new ImageCanvas(m_rightScroll);
    m_rightScroll->setWidget(m_rightCanvas);

    m_sideSplitter->addWidget(m_leftScroll);
    m_sideSplitter->addWidget(m_rightScroll);
    m_sideSplitter->setSizes({1, 1});
    m_viewStack->addWidget(m_sideSplitter);

    m_compositeScroll = new QScrollArea(this);
    m_compositeScroll->setAlignment(Qt::AlignCenter);
    m_compositeCanvas = new ImageCanvas(m_compositeScroll);
    m_compositeScroll->setWidget(m_compositeCanvas);
    m_viewStack->addWidget(m_compositeScroll);

    layout->addWidget(m_viewStack, 1);

    auto handleWheelDelta = [this](int delta) {
        if (delta > 0) {
            zoomIn();
        } else if (delta < 0) {
            zoomOut();
        }
    };
    m_leftCanvas->onWheelZoomDelta = handleWheelDelta;
    m_rightCanvas->onWheelZoomDelta = handleWheelDelta;
    m_compositeCanvas->onWheelZoomDelta = handleWheelDelta;

    connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ImageDiffWidget::onModeChanged);
    connect(m_paramSlider, &QSlider::valueChanged,
            this, &ImageDiffWidget::onSliderChanged);
    connect(zoomInBtn, &QToolButton::clicked, this, &ImageDiffWidget::zoomIn);
    connect(zoomOutBtn, &QToolButton::clicked, this, &ImageDiffWidget::zoomOut);
    connect(zoom100Btn, &QToolButton::clicked, this, &ImageDiffWidget::zoomReset);
    connect(zoomFitBtn, &QToolButton::clicked, this, &ImageDiffWidget::zoomFit);
    connect(hexBtn, &QToolButton::clicked, this, &ImageDiffWidget::requestHexView);

    connect(m_leftScroll->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this]() {
        syncScrollAreas(m_leftScroll, m_rightScroll);
    });
    connect(m_leftScroll->verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() {
        syncScrollAreas(m_leftScroll, m_rightScroll);
    });
    connect(m_rightScroll->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this]() {
        syncScrollAreas(m_rightScroll, m_leftScroll);
    });
    connect(m_rightScroll->verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() {
        syncScrollAreas(m_rightScroll, m_leftScroll);
    });

    onModeChanged(0);
}

bool ImageDiffWidget::isSupportedImageFile(const QString &path) {
    if (path.isEmpty()) {
        return false;
    }
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) {
        return false;
    }
    const QByteArray ext = fi.suffix().toLower().toLatin1();
    if (ext.isEmpty()) {
        return false;
    }
    static QSet<QByteArray> formats;
    if (formats.isEmpty()) {
        const auto supported = QImageReader::supportedImageFormats();
        for (const QByteArray &fmt : supported) {
            formats.insert(fmt.toLower());
        }
    }
    return formats.contains(ext);
}

void ImageDiffWidget::syncScrollAreas(QScrollArea *source, QScrollArea *target) {
    if (m_syncingScroll || !source || !target) {
        return;
    }
    m_syncingScroll = true;
    target->horizontalScrollBar()->setValue(source->horizontalScrollBar()->value());
    target->verticalScrollBar()->setValue(source->verticalScrollBar()->value());
    m_syncingScroll = false;
}

void ImageDiffWidget::setImages(const QString &leftPath, const QString &rightPath) {
    m_leftPath = leftPath;
    m_rightPath = rightPath;

    const QFileInfo lFi(leftPath);
    const QFileInfo rFi(rightPath);
    m_leftBytes = (lFi.exists() && lFi.isFile()) ? lFi.size() : 0;
    m_rightBytes = (rFi.exists() && rFi.isFile()) ? rFi.size() : 0;

    m_leftImg = (!leftPath.isEmpty() && lFi.exists())
                    ? QImage(leftPath).convertToFormat(QImage::Format_ARGB32)
                    : QImage();
    m_rightImg = (!rightPath.isEmpty() && rFi.exists())
                     ? QImage(rightPath).convertToFormat(QImage::Format_ARGB32)
                     : QImage();

    m_fitToWindow = true;
    recomputePixelDiff();
    zoomFit();
}

void ImageDiffWidget::recomputePixelDiff() {
    const int maxW = std::max(m_leftImg.width(), m_rightImg.width());
    const int maxH = std::max(m_leftImg.height(), m_rightImg.height());
    m_diffPixelCount = 0;
    m_totalPixelCount = static_cast<qint64>(maxW) * static_cast<qint64>(maxH);

    if (maxW <= 0 || maxH <= 0) {
        m_diffImg = QImage();
        updateInfoBanner();
        return;
    }

    const int tolerance = (m_mode == ViewMode::PixelDiff) ? m_paramSlider->value() : 0;
    m_diffImg = QImage(maxW, maxH, QImage::Format_ARGB32);

    for (int y = 0; y < maxH; ++y) {
        auto *outLine = reinterpret_cast<QRgb *>(m_diffImg.scanLine(y));
        const bool inLeftY = (y < m_leftImg.height());
        const bool inRightY = (y < m_rightImg.height());
        const auto *lLine = inLeftY ? reinterpret_cast<const QRgb *>(m_leftImg.constScanLine(y)) : nullptr;
        const auto *rLine = inRightY ? reinterpret_cast<const QRgb *>(m_rightImg.constScanLine(y)) : nullptr;

        for (int x = 0; x < maxW; ++x) {
            const bool inL = inLeftY && (x < m_leftImg.width());
            const bool inR = inRightY && (x < m_rightImg.width());

            if (inL && inR) {
                const QRgb pl = lLine[x];
                const QRgb pr = rLine[x];
                const int dMax = std::max({std::abs(qRed(pl) - qRed(pr)),
                                           std::abs(qGreen(pl) - qGreen(pr)),
                                           std::abs(qBlue(pl) - qBlue(pr)),
                                           std::abs(qAlpha(pl) - qAlpha(pr))});
                if (dMax > tolerance) {
                    ++m_diffPixelCount;
                    outLine[x] = qRgba(255, 24, 120, 255);
                } else {
                    const int gray = qGray(pl);
                    outLine[x] = qRgba(gray, gray, gray, std::max(80, qAlpha(pl) / 2));
                }
            } else {
                ++m_diffPixelCount;
                outLine[x] = qRgba(255, 165, 0, 230);
            }
        }
    }

    updateInfoBanner();
}

void ImageDiffWidget::updateInfoBanner() {
    const QString lDesc = m_leftImg.isNull()
                              ? tr("Missing")
                              : QStringLiteral("%1×%2 (%3)")
                                    .arg(m_leftImg.width())
                                    .arg(m_leftImg.height())
                                    .arg(FolderTreeModel::formatFileSize(m_leftBytes));
    const QString rDesc = m_rightImg.isNull()
                              ? tr("Missing")
                              : QStringLiteral("%1×%2 (%3)")
                                    .arg(m_rightImg.width())
                                    .arg(m_rightImg.height())
                                    .arg(FolderTreeModel::formatFileSize(m_rightBytes));

    double pct = 0.0;
    if (m_totalPixelCount > 0) {
        pct = (static_cast<double>(m_diffPixelCount) * 100.0) / static_cast<double>(m_totalPixelCount);
    }

    const QString diffSummary = (m_diffPixelCount == 0 && !m_leftImg.isNull() && !m_rightImg.isNull())
                                    ? tr("Identical pixels")
                                    : tr("%1 px changed (%2%)")
                                          .arg(m_diffPixelCount)
                                          .arg(pct, 0, 'f', 2);

    m_infoLabel->setText(tr("Left: %1  |  Right: %2  |  %3").arg(lDesc, rDesc, diffSummary));
}

void ImageDiffWidget::onModeChanged(int index) {
    m_mode = static_cast<ViewMode>(std::clamp(index, 0, 3));

    if (m_mode == ViewMode::SideBySide) {
        m_sliderLabel->setVisible(false);
        m_paramSlider->setVisible(false);
        m_viewStack->setCurrentWidget(m_sideSplitter);
    } else if (m_mode == ViewMode::SwipeCurtain) {
        m_sliderLabel->setText(tr("Split:"));
        m_sliderLabel->setVisible(true);
        m_paramSlider->setRange(0, 100);
        m_paramSlider->setValue(50);
        m_paramSlider->setVisible(true);
        m_viewStack->setCurrentWidget(m_compositeScroll);
    } else if (m_mode == ViewMode::AlphaBlend) {
        m_sliderLabel->setText(tr("Blend:"));
        m_sliderLabel->setVisible(true);
        m_paramSlider->setRange(0, 100);
        m_paramSlider->setValue(50);
        m_paramSlider->setVisible(true);
        m_viewStack->setCurrentWidget(m_compositeScroll);
    } else {
        m_sliderLabel->setText(tr("Tolerance:"));
        m_sliderLabel->setVisible(true);
        m_paramSlider->setRange(0, 128);
        m_paramSlider->setValue(0);
        m_paramSlider->setVisible(true);
        recomputePixelDiff();
        m_viewStack->setCurrentWidget(m_compositeScroll);
    }

    updateCanvases();
}

void ImageDiffWidget::onSliderChanged(int) {
    if (m_mode == ViewMode::PixelDiff) {
        recomputePixelDiff();
    }
    updateCanvases();
}

void ImageDiffWidget::zoomIn() {
    m_fitToWindow = false;
    m_zoom = std::min(8.0, m_zoom * 1.25);
    updateCanvases();
}

void ImageDiffWidget::zoomOut() {
    m_fitToWindow = false;
    m_zoom = std::max(0.1, m_zoom / 1.25);
    updateCanvases();
}

void ImageDiffWidget::zoomReset() {
    m_fitToWindow = false;
    m_zoom = 1.0;
    updateCanvases();
}

void ImageDiffWidget::zoomFit() {
    m_fitToWindow = true;
    const int maxW = std::max({1, m_leftImg.width(), m_rightImg.width()});
    const int maxH = std::max({1, m_leftImg.height(), m_rightImg.height()});

    const int availW = (m_mode == ViewMode::SideBySide)
                           ? std::max(240, (width() - 48) / 2)
                           : std::max(240, width() - 32);
    const int availH = std::max(180, height() - 64);

    const double scale = std::min({1.0,
                                   static_cast<double>(availW) / static_cast<double>(maxW),
                                   static_cast<double>(availH) / static_cast<double>(maxH)});
    m_zoom = std::clamp(scale, 0.1, 8.0);
    updateCanvases();
}

void ImageDiffWidget::updateCanvases() {
    m_zoomLabel->setText(QStringLiteral("%1%").arg(qRound(m_zoom * 100.0)));

    if (m_mode == ViewMode::SideBySide) {
        m_leftCanvas->setSingleImage(m_leftImg, m_zoom);
        m_rightCanvas->setSingleImage(m_rightImg, m_zoom);
    } else if (m_mode == ViewMode::PixelDiff) {
        m_compositeCanvas->setSingleImage(m_diffImg, m_zoom);
    } else {
        m_compositeCanvas->setComposite(m_mode, m_leftImg, m_rightImg, m_zoom, m_paramSlider->value());
    }
}

} // namespace comparito
