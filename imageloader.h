#pragma once

#include <QPixmap>
#include <QString>

class AppConfig;

// Outcome of loading one image file.
struct LoadResult {
    enum class Status {
        Loaded,       // pixmap holds the image
        OpenFailed,   // the source file could not be read
        ConvertFailed,// the ImageMagick proxy step failed
        DecodeFailed  // the pixmap is null (like a failed QPixmap::load)
    };

    QPixmap pixmap;
    QString error; // empty on success
    Status status = Status::Loaded;
};

// Loads image files, converting formats Qt cannot decode through ImageMagick
// first (cached by content hash in the temp directory).
class ImageLoader {
public:
    // True when `suffix` (without the dot) needs the ImageMagick proxy step.
    static bool needsProxy(const QString &suffix);

    // Loads `file`. On OpenFailed/ConvertFailed the caller must leave its
    // current pixmap untouched; on DecodeFailed the pixmap is null, exactly
    // like QPixmap::load.
    static LoadResult load(const QString &file, const AppConfig &config);
};
