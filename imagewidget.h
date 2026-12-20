#pragma once

#include <QPixmap>
#include <QString>
#include <QWidget>

// Displays an image at an arbitrary scale without ever materializing the
// scaled image: the widget's geometry is the full displayed size (cheap), and
// paintEvent draws only the exposed rectangle, scaled from the original.
class ImageWidget : public QWidget
{
    Q_OBJECT

public:
    // Extra source pixels drawn around the exposed region so smooth sampling at
    // a repaint boundary matches a full-image scale.
    static constexpr int SourceMargin = 2;

    explicit ImageWidget(QWidget *parent = nullptr);

    void setImage(const QPixmap &image);
    QPixmap image() const { return m_image; }

    // Checkerboard backdrop for transparent images: same size as the image,
    // 1px squares, built once in setImage(). Null when the image has no alpha.
    QPixmap checkerboard() const { return m_checkerboard; }

    // Text shown instead of the image (load errors). Empty clears it.
    void setMessage(const QString &message);
    QString message() const { return m_message; }

    // Geometry of the scaled image; the widget resizes itself to it.
    void setDisplayedSize(const QSize &size);
    QSize displayedSize() const { return m_displayedSize; }

    // Maps a rectangle in widget coordinates to the original image pixels
    // (grown by `margin` and clamped to the image).
    static QRect sourceRectForTarget(const QRect &target, const QSize &displayed, const QSize &image,
                                     int margin = 0);
    // The inverse: the widget rectangle that shows `source`.
    static QRect targetRectForSource(const QRect &source, const QSize &displayed, const QSize &image);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QPixmap m_image;
    QPixmap m_checkerboard;
    QSize m_displayedSize;
    QString m_message;
};
