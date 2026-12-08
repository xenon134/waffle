#pragma once

#include "zoommodel.h"

#include <QPixmap>
#include <QScrollArea>

class ImageWidget;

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

signals:
    void zoomChanged();
    void contextMenuRequested(const QPoint &globalPos);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    ImageWidget *m_widget = nullptr;
    QPixmap m_originalPixmap;
    ZoomModel m_zoom;
    QPoint m_lastMousePos;
    bool m_panning = false;
};
