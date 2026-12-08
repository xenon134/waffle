#include "imagecanvas.h"

#include "imagewidget.h"

#include <QCursor>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>

ImageCanvas::ImageCanvas(QWidget *parent)
    : QScrollArea(parent)
{
    m_widget = new ImageWidget;

    setWidget(m_widget);
    setAlignment(Qt::AlignCenter);
    setWidgetResizable(false);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::NoFocus);
    viewport()->installEventFilter(this);
}

void ImageCanvas::setPixmap(const QPixmap &pixmap)
{
    m_originalPixmap = pixmap;
    m_widget->setImage(pixmap);
}

void ImageCanvas::setZoomState(ZoomModel::State state)
{
    m_zoom.setState(state);
    updateImage();
}

void ImageCanvas::updateImage()
{
    if (m_originalPixmap.isNull()) return;

    // Only the widget's geometry is set here; the pixels are scaled in
    // paintEvent, so memory stays proportional to the viewport, not to the
    // zoomed image.
    QSize displayed;
    switch (m_zoom.state()) {
    case ZoomModel::State::One:
        displayed = m_originalPixmap.size();
        break;
    case ZoomModel::State::Fit: {
        // Exactly what QPixmap::scaled(viewport, KeepAspectRatio) produced.
        displayed = m_originalPixmap.size();
        displayed.scale(viewport()->size(), Qt::KeepAspectRatio);
        displayed.rwidth() = std::max(displayed.width(), 1);
        displayed.rheight() = std::max(displayed.height(), 1);
        break;
    }
    case ZoomModel::State::Custom:
        displayed = m_zoom.customSize(m_originalPixmap.size());
        break;
    }

    m_widget->setDisplayedSize(displayed);
    emit zoomChanged();
}

void ImageCanvas::zoomAt(int direction, const QPoint &viewportPos)
{
    if (m_originalPixmap.isNull()) return;

    // Order matters: old zoom, old scroll, image point, new zoom, then apply.
    const double oldZoom = m_zoom.effectiveZoom(m_widget->displayedSize().width(), m_originalPixmap.width());
    const QPoint oldScroll(horizontalScrollBar()->value(), verticalScrollBar()->value());
    const QPointF imagePos = QPointF(viewportPos + oldScroll) / oldZoom;

    double newLevel = ZoomModel::nextLevel(oldZoom, direction, m_originalPixmap.size());
    if (direction == 0) return;
    // No maximum below; cap zoom at min(viewport width, height) / 1px.
    newLevel = std::min(newLevel, ZoomModel::maxLevel(viewport()->size()));

    m_zoom.setState(ZoomModel::State::Custom);
    m_zoom.setLevel(newLevel);
    updateImage();

    const QPoint scroll = ZoomModel::anchoredScroll(imagePos, newLevel, viewportPos);
    horizontalScrollBar()->setValue(scroll.x());
    verticalScrollBar()->setValue(scroll.y());
}

void ImageCanvas::panByWheel(QWheelEvent *wheelEvent)
{
    QScrollBar *hBar = horizontalScrollBar();
    QScrollBar *vBar = verticalScrollBar();

    QPoint pixels = wheelEvent->pixelDelta(); // trackpads report smooth pixel scrolling
    if (pixels.isNull()) {
        // One classic wheel notch is 120 eighths of a degree; convert to
        // scrollbar steps, like QScrollArea would.
        const QPoint angle = wheelEvent->angleDelta();
        pixels.setX(angle.x() * hBar->singleStep() / 120);
        pixels.setY(angle.y() * vBar->singleStep() / 120);
    }

    if (pixels.x() != 0) hBar->setValue(hBar->value() - pixels.x());
    if (pixels.y() != 0) vBar->setValue(vBar->value() - pixels.y());
}

void ImageCanvas::resizeEvent(QResizeEvent *event)
{
    QScrollArea::resizeEvent(event);
    // The maximum zoom follows the viewport size; re-clamp a custom zoom when
    // the viewport shrinks past the previously allowed maximum.
    if (m_zoom.state() == ZoomModel::State::Custom) {
        const double maxLevel = ZoomModel::maxLevel(viewport()->size());
        if (m_zoom.level() > maxLevel) {
            m_zoom.setLevel(maxLevel);
            updateImage();
        }
    }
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
            if (m_zoomLocked) {
                panByWheel(wheelEvent);
            } else {
                zoomAt(wheelEvent->angleDelta().y(), wheelEvent->position().toPoint());
            }
            return true;
        } else if (event->type() == QEvent::ContextMenu) {
            emit contextMenuRequested(QCursor::pos());
            return true;
        }
    }
    return QScrollArea::eventFilter(obj, event);
}
