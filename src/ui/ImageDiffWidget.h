#pragma once

#include <QImage>
#include <QPoint>
#include <QString>
#include <QWidget>

class QComboBox;
class QLabel;
class QScrollArea;
class QSlider;
class QSplitter;
class QStackedWidget;
class QToolButton;

namespace comparito {

class ImageDiffWidget : public QWidget {
    Q_OBJECT

public:
    enum class ViewMode {
        SideBySide = 0,
        SwipeCurtain = 1,
        AlphaBlend = 2,
        PixelDiff = 3
    };

    explicit ImageDiffWidget(QWidget *parent = nullptr);

    static bool isSupportedImageFile(const QString &path);

    void setImages(const QString &leftPath, const QString &rightPath);

signals:
    void requestHexView();

private slots:
    void onModeChanged(int index);
    void onSliderChanged(int value);
    void zoomIn();
    void zoomOut();
    void zoomReset();
    void zoomFit();

private:
    class ImageCanvas;

    void recomputePixelDiff();
    void updateInfoBanner();
    void updateCanvases();
    void syncScrollAreas(QScrollArea *source, QScrollArea *target);

    QString m_leftPath;
    QString m_rightPath;
    QImage m_leftImg;
    QImage m_rightImg;
    QImage m_diffImg;
    qint64 m_leftBytes = 0;
    qint64 m_rightBytes = 0;
    qint64 m_diffPixelCount = 0;
    qint64 m_totalPixelCount = 0;

    ViewMode m_mode = ViewMode::SideBySide;
    double m_zoom = 1.0;
    bool m_fitToWindow = true;
    bool m_syncingScroll = false;

    QLabel *m_infoLabel = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QLabel *m_sliderLabel = nullptr;
    QSlider *m_paramSlider = nullptr;
    QLabel *m_zoomLabel = nullptr;

    QStackedWidget *m_viewStack = nullptr;
    QSplitter *m_sideSplitter = nullptr;
    QScrollArea *m_leftScroll = nullptr;
    QScrollArea *m_rightScroll = nullptr;
    ImageCanvas *m_leftCanvas = nullptr;
    ImageCanvas *m_rightCanvas = nullptr;

    QScrollArea *m_compositeScroll = nullptr;
    ImageCanvas *m_compositeCanvas = nullptr;
};

} // namespace comparito
