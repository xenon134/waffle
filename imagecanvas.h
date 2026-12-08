#pragma once

#include "zoommodel.h"

#include <QPixmap>
#include <QScrollArea>

class ImageWidget;
class QWheelEvent;

// The image display area: owns the scroll area, the image label, the viewport
// event filter (pan, wheel, context menu) and the zoom model.
class ImageCanvas : public QScrollArea
{
    Q_OBJECT

public:
    explicit ImageCanvas(QWidget *parent = nullptr);

    // Stores the decoded image; the next updateImage() renders it.
    void setPixmap(const QPixmap &pixmap);
    QPixmap pixmap() const { return m_originalPixmap; }
    ImageWidget *imageWidget() const { return m_widget; }

    ZoomModel &zoom() { return m_zoom; }
    const ZoomModel &zoom() const { return m_zoom; }

    void setZoomState(ZoomModel::State state);
    void updateImage();

    // One zoom step at `viewportPos` (viewport coordinates): direction > 0
    // zooms in, < 0 zooms out, 0 does nothing.
    void zoomAt(int direction, const QPoint &viewportPos);

    // Zoom lock: when true, wheel scrolling pans the image (vertical scrolls
    // up/down, horizontal scrolls left/right, 2D/trackpad scrolling pans both)
    // instead of zooming. Defaults to false (wheel scrolling zooms).
    void setZoomLocked(bool locked) { m_zoomLocked = locked; }
    bool isZoomLocked() const { return m_zoomLocked; }

signals:
    void zoomChanged();
    void contextMenuRequested(const QPoint &globalPos);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    // Scrolls by one wheel event in zoom-lock (pan) mode.
    void panByWheel(QWheelEvent *wheelEvent);

    ImageWidget *m_widget = nullptr;
    QPixmap m_originalPixmap;
    ZoomModel m_zoom;
    QPoint m_lastMousePos;
    bool m_panning = false;
    bool m_zoomLocked = false;
};
