#pragma once

#include <QRect>
#include <QStringList>

// Result of mapping the saved window geometry onto the available screen area.
struct StartupGeometry {
    bool maximized;
    QRect rect;
};

// Resolves the config file path: an explicit WaffleImager_config environment
// variable wins (even when it is set to an empty value), otherwise
// <application dir>/config.ini.
QString resolveConfigPath();

// Turns command-line arguments (excluding argv[0]) into the list of images to
// open. An empty result means "no images", which the caller treats as casual
// browsing mode.
QStringList resolveStartupImages(const QStringList &args);

// Applies the saved window geometry (x/y/w/h, with -1 meaning "not saved") to
// the available screen rectangle. Returns whether to start maximized, or the
// clamped geometry to use otherwise.
StartupGeometry computeStartupGeometry(int x, int y, int w, int h, const QRect &available);
