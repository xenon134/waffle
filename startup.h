#pragma once

#include <QRect>
#include <QStringList>

// Result of mapping the saved window geometry onto the available screen area.
struct StartupGeometry {
    bool maximized;
    QRect rect;
};

// Turns command-line arguments (excluding argv[0]) into the list of images to
// open. An empty result means "no images", which the caller treats as casual
// browsing mode.
QStringList resolveStartupImages(const QStringList &args);

// Applies the saved window geometry (x/y/w/h, with -1 meaning "not saved") to
// the available screen rectangle. Returns whether to start maximized, or the
// clamped geometry to use otherwise.
StartupGeometry computeStartupGeometry(int x, int y, int w, int h, const QRect &available);
