#include "imagecanvas.h"

#include <QCursor>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QWheelEvent>

ImageCanvas::ImageCanvas(QWidget *parent)
    : QScrollArea(parent)
{
    m_label = new QLabel;
    m_label->setAlignment(Qt::AlignCenter);

    setWidget(m_label);
    setAlignment(Qt::AlignCenter);
    setWidgetResizable(false);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::NoFocus);
    viewport()->installEventFilter(this);
}

void ImageCanvas::setZoomState(ZoomModel::State state)
{
    m_zoom.setState(state);
    updateImage();
}

void ImageCanvas::updateImage()
{
    if (m_originalPixmap.isNull()) return;

    // Mirrors the pre-refactor updateImage exactly. Fit keeps passing the
    // viewport (not a pre-scaled target: QSize rounding would change the
    // result) and decides Fast/Smooth on the ideal fit ratio; Custom uses the
    // level for both the size and the decision.
    QPixmap scaled;
    const QSize viewportSize = viewport()->size();
    switch (m_zoom.state()) {
    case ZoomModel::State::One:
        scaled = m_originalPixmap;
        break;
    case ZoomModel::State::Fit: {
        const double scale = ZoomModel::fitScale(m_originalPixmap.size(), viewportSize);
        scaled = m_originalPixmap.scaled(viewportSize, Qt::KeepAspectRatio, ZoomModel::transform(scale));
        break;
    }
    case ZoomModel::State::Custom:
        scaled = m_originalPixmap.scaled(m_zoom.customSize(m_originalPixmap.size()), Qt::KeepAspectRatio,
                                         ZoomModel::transform(m_zoom.level()));
        break;
    }

    if (scaled.hasAlpha()) scaled = compositeOnWhite(scaled);

    m_label->setPixmap(scaled);
    m_label->resize(scaled.size());
    emit zoomChanged();
}

void ImageCanvas::zoomAt(int direction, const QPoint &viewportPos)
{
    if (m_originalPixmap.isNull()) return;

    // Order matters: old zoom, old scroll, image point, new zoom, then apply.
    const double oldZoom = m_zoom.effectiveZoom(m_label->pixmap().width(), m_originalPixmap.width());
    const QPoint oldScroll(horizontalScrollBar()->value(), verticalScrollBar()->value());
    const QPointF imagePos = QPointF(viewportPos + oldScroll) / oldZoom;

    const double newLevel = ZoomModel::nextLevel(oldZoom, direction, m_originalPixmap.size());
    if (direction == 0) return;

    m_zoom.setState(ZoomModel::State::Custom);
    m_zoom.setLevel(newLevel);
    updateImage();

    const QPoint scroll = ZoomModel::anchoredScroll(imagePos, newLevel, viewportPos);
    horizontalScrollBar()->setValue(scroll.x());
    verticalScrollBar()->setValue(scroll.y());
}

bool ImageCanvas::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == viewport()) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                m_panning = true;
                m_lastMousePos = mouseEvent->pos();
                setCursor(Qt::ClosedHandCursor);
                return true;
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (m_panning) {
                const QPoint delta = mouseEvent->pos() - m_lastMousePos;
                m_lastMousePos = mouseEvent->pos();
                horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
                verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                m_panning = false;
                setCursor(Qt::ArrowCursor);
                return true;
            }
        } else if (event->type() == QEvent::Wheel) {
            auto *wheelEvent = static_cast<QWheelEvent *>(event);
            zoomAt(wheelEvent->angleDelta().y(), wheelEvent->position().toPoint());
            return true;
        } else if (event->type() == QEvent::ContextMenu) {
            emit contextMenuRequested(QCursor::pos());
            return true;
        }
    }
    return QScrollArea::eventFilter(obj, event);
}

QPixmap ImageCanvas::compositeOnWhite(const QPixmap &scaled) const
{
    QPixmap background(scaled.size());
    background.fill(Qt::white);
    QPainter painter(&background);
    painter.drawPixmap(0, 0, scaled);
    painter.end();
    return background;
}
