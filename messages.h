#pragma once

#include <QString>

// Every user-visible message, once. Grows while the refactor progresses; the
// text must stay byte-for-byte identical to the pre-refactor strings.
namespace Messages {

inline QString failedToOpenFile(const QString &name)
{
    return QStringLiteral("Failed to open file: ") + name;
}

inline QString failedToConvert(const QString &name)
{
    return QStringLiteral("Failed to convert %1 (check that ImageMagick is installed, or set magickPath in config.ini)")
        .arg(name);
}

inline QString failedToLoadImage(const QString &name)
{
    return QStringLiteral("Failed to load image: ") + name;
}

} // namespace Messages
