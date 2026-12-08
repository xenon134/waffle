#include "imagewidget.h"

#include "zoommodel.h"

#include <QPaintEvent>
#include <QPainter>

#include <algorithm>

ImageWidget::ImageWidget(QWidget *parent)
    : QWidget(parent)
{
}

void ImageWidget::setImage(const QPixmap &image)
{
    m_image = image;
    m_message.clear();
    update();
}

void ImageWidget::setMessage(const QString &message)
{
    m_message = message;
    update();
}

void ImageWidget::setDisplayedSize(const QSize &size)
{
    m_displayedSize = size;
    resize(size);
    update();
}

QRect ImageWidget::sourceRectForTarget(const QRect &target, const QSize &displayed, const QSize &image,
                                      int margin)
{
    if (image.isEmpty() || displayed.isEmpty()) return QRect();
    const double scaleX = double(displayed.width()) / image.width();
    const double scaleY = double(displayed.height()) / image.height();

    QRect source = QRectF(target.x() / scaleX, target.y() / scaleY,
                          target.width() / scaleX, target.height() / scaleY).toAlignedRect();
    source = source.adjusted(-margin, -margin, margin, margin);
    return source.intersected(QRect(QPoint(0, 0), image));
}

QRect ImageWidget::targetRectForSource(const QRect &source, const QSize &displayed, const QSize &image)
{
    if (image.isEmpty() || displayed.isEmpty()) return QRect();
    const double scaleX = double(displayed.width()) / image.width();
    const double scaleY = double(displayed.height()) / image.height();
    return QRectF(source.x() * scaleX, source.y() * scaleY,
                  source.width() * scaleX, source.height() * scaleY).toAlignedRect();
}

QSize ImageWidget::sizeHint() const
{
    return m_displayedSize;
}

void ImageWidget::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);

    if (!m_message.isEmpty() || m_image.isNull()) {
        painter.setPen(Qt::black);
        // Centered in what is actually visible, not in the (possibly huge) widget.
        painter.drawText(visibleRegion().boundingRect(), Qt::AlignCenter, m_message);
        return;
    }

    const QRect source = sourceRectForTarget(event->rect(), m_displayedSize, m_image.size(), SourceMargin);
    if (source.isEmpty()) return;
    const QRect target = targetRectForSource(source, m_displayedSize, m_image.size());

    if (m_image.hasAlpha()) painter.fillRect(target, Qt::white);

    const double scale = double(m_displayedSize.width()) / m_image.width();
    painter.setRenderHint(QPainter::SmoothPixmapTransform,
                          ZoomModel::transform(scale) == Qt::SmoothTransformation);
    painter.drawPixmap(target, m_image, source);
}
