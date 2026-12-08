#pragma once

#include <QPoint>
#include <QPointF>
#include <QSize>
#include <Qt>

// Pure zoom state and math for the image canvas. No widgets.
class ZoomModel {
public:
    enum class State { Fit, One, Custom };

    State state() const { return m_state; }
    double level() const { return m_level; }

    // Switching to One resets the level to 1.0 (historical behavior);
    // Custom keeps the level.
    void setState(State state);
    void setLevel(double level) { m_level = level; }

    // Zoom currently displayed: Fit is the displayed width over the original
    // width (Q07), One is 1.0, Custom is the level.
    double effectiveZoom(int displayedWidth, int originalWidth) const;

    // Transformation mode: Fast when the zoom is above the threshold.
    static Qt::TransformationMode transform(double zoom);

    // Next zoom level for a step: up multiplies, down divides and clamps to
    // 1/min(width,height); direction 0 leaves the level alone.
    static double nextLevel(double oldZoom, int direction, const QSize &imageSize);

    // Maximum zoom level for a viewport: min(viewport width, height) / 1px,
    // i.e. one original pixel may grow to fill the smaller viewport side.
    // Never below 1. The caller clamps the result of nextLevel to this.
    static double maxLevel(const QSize &viewport);

    // Scale factor for Fit: min of the two ratios (may exceed 1 - Fit upscales).
    static double fitScale(const QSize &imageSize, const QSize &viewport);

    // Size of the image at the Custom level (at least 1x1).
    QSize customSize(const QSize &imageSize) const;

    // Scroll position that keeps `imagePos` under the mouse, with the
    // historical truncating cast.
    static QPoint anchoredScroll(const QPointF &imagePos, double newLevel, const QPoint &mousePos);

private:
    State m_state = State::Fit;
    double m_level = 1.0;
};
