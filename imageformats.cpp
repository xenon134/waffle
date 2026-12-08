#include "imageformats.h"

#include <QSet>

bool isSupportedImageSuffix(const QString &suffix)
{
    static const QSet<QString> supported = {
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("jpe"),
        QStringLiteral("jfif"), QStringLiteral("png"), QStringLiteral("gif"),
        QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("dib"),
        QStringLiteral("ico"), QStringLiteral("tiff"), QStringLiteral("tif"),
        QStringLiteral("svg"), QStringLiteral("svgz"), QStringLiteral("heic"),
        QStringLiteral("heif"), QStringLiteral("avif"), QStringLiteral("tga"),
        QStringLiteral("psd"), QStringLiteral("dng"), QStringLiteral("hdr"),
        QStringLiteral("exr"), QStringLiteral("jp2"), QStringLiteral("j2k"),
        QStringLiteral("jpx"), QStringLiteral("jpm"), QStringLiteral("mj2"),
        QStringLiteral("pnm"), QStringLiteral("pbm"), QStringLiteral("pgm"),
        QStringLiteral("ppm"), QStringLiteral("xbm"), QStringLiteral("xpm"),
        QStringLiteral("dds")
    };
    return supported.contains(suffix.toLower());
}

bool needsProxy(const QString &suffix)
{
    static const QSet<QString> proxySuffixes = {"heic", "heif", "avif", "jp2", "j2k", "jpx"};
    return proxySuffixes.contains(suffix.toLower());
}
