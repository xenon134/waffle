#include "zoommodel.h"

#include <algorithm>

namespace {
constexpr double ZoomStep = 1.08383;
constexpr double FastTransformZoom = 4.0;
}

void ZoomModel::setState(State state)
{
    m_state = state;
    if (state == State::One) m_level = 1.0;
}

double ZoomModel::effectiveZoom(int displayedWidth, int originalWidth) const
{
    switch (m_state) {
    case State::Fit:
        // Q07: the zoom actually shown, not the ideal ratio.
        return originalWidth > 0 ? double(displayedWidth) / originalWidth : 1.0;
    case State::One:
        return 1.0;
    case State::Custom:
        return m_level;
    }
    return 1.0;
}

Qt::TransformationMode ZoomModel::transform(double zoom)
{
    return zoom > FastTransformZoom ? Qt::FastTransformation : Qt::SmoothTransformation;
}

double ZoomModel::nextLevel(double oldZoom, int direction, const QSize &imageSize)
{
    if (direction > 0) return oldZoom * ZoomStep;
    if (direction < 0) {
        double level = oldZoom / ZoomStep;
        // You cannot reduce an image below a single indivisible pixel.
        const double minZoom = 1.0 / std::min(imageSize.width(), imageSize.height());
        if (level < minZoom) level = minZoom;
        return level;
    }
    return oldZoom; // direction 0: no change (the caller keeps its state)
}

double ZoomModel::fitScale(const QSize &imageSize, const QSize &viewport)
{
    if (imageSize.width() <= 0 || imageSize.height() <= 0) return 1.0;
    const double ratioW = double(viewport.width()) / imageSize.width();
    const double ratioH = double(viewport.height()) / imageSize.height();
    return std::min(ratioW, ratioH);
}

QSize ZoomModel::customSize(const QSize &imageSize) const
{
    QSize size = imageSize * m_level;
    if (size.width() < 1) size.setWidth(1);
    if (size.height() < 1) size.setHeight(1);
    return size;
}

QPoint ZoomModel::anchoredScroll(const QPointF &imagePos, double newLevel, const QPoint &mousePos)
{
    const QPointF newContentPos = imagePos * newLevel;
    return QPoint(static_cast<int>(newContentPos.x() - mousePos.x()),
                  static_cast<int>(newContentPos.y() - mousePos.y()));
}
