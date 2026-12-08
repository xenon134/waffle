#pragma once

#include <QString>

// The two format lists in one place, so they cannot drift apart.

// True when `suffix` (without the dot) is an extension we can display.
bool isSupportedImageSuffix(const QString &suffix);

// True when the suffix needs the ImageMagick proxy step (Qt cannot decode it).
bool needsProxy(const QString &suffix);
