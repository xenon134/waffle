#pragma once

// Fixtures are generated in code, never committed. All files are written into
// a caller-provided directory (tests pass a QTemporaryDir inside the temp root).
// testfiles/ is only ever read, through WAFFLE_TESTFILES_DIR (set by CTest).

#include <QBuffer>
#include <QByteArray>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QString>

namespace Fixtures {

inline QString testfilesDir()
{
    return qEnvironmentVariable("WAFFLE_TESTFILES_DIR");
}

// 8x8 PNG, four distinct quadrant colors: red, green, blue, yellow.
inline QString quadrantPng(const QString &dir, const QString &name = QStringLiteral("quad.png"))
{
    QImage image(8, 8, QImage::Format_ARGB32);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const QColor color = (y < 4) ? (x < 4 ? QColor(Qt::red) : QColor(Qt::green))
                                        : (x < 4 ? QColor(Qt::blue) : QColor(Qt::yellow));
            image.setPixelColor(x, y, color);
        }
    }
    const QString path = QDir(dir).filePath(name);
    image.save(path, "PNG");
    return path;
}

// 4x4 ARGB PNG: (0,0) and (0,1) fully transparent, (1,0) half-transparent red, rest opaque blue.
inline QString alphaPng(const QString &dir, const QString &name = QStringLiteral("alpha.png"))
{
    QImage image(4, 4, QImage::Format_ARGB32);
    image.fill(QColor(0, 0, 255, 255));
    image.setPixelColor(0, 0, QColor(0, 0, 0, 0));
    image.setPixelColor(1, 0, QColor(255, 0, 0, 128));
    image.setPixelColor(0, 1, QColor(0, 0, 0, 0));
    const QString path = QDir(dir).filePath(name);
    image.save(path, "PNG");
    return path;
}

// Solid-color PNG of an arbitrary size.
inline QString solidPng(const QString &dir, int width, int height,
                        const QColor &color = QColor(Qt::darkCyan),
                        const QString &name = QString())
{
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(color);
    const QString path = QDir(dir).filePath(name.isEmpty()
        ? QStringLiteral("solid_%1x%2.png").arg(width).arg(height)
        : name);
    image.save(path, "PNG");
    return path;
}

// Solid-color JPEG of an arbitrary size.
inline QString solidJpeg(const QString &dir, int width, int height,
                         const QColor &color = QColor(Qt::darkGreen),
                         const QString &name = QStringLiteral("solid.jpg"))
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(color);
    const QString path = QDir(dir).filePath(name);
    image.save(path, "JPEG");
    return path;
}

inline QString oneByOnePng(const QString &dir) { return solidPng(dir, 1, 1, Qt::magenta, QStringLiteral("one.png")); }
inline QString widePng(const QString &dir) { return solidPng(dir, 4000, 1, Qt::darkGray, QStringLiteral("wide.png")); }
inline QString tallPng(const QString &dir) { return solidPng(dir, 1, 400, Qt::darkYellow, QStringLiteral("tall.png")); }

// A valid JPEG generated in memory and then truncated to half its bytes.
inline QString truncatedJpeg(const QString &dir, const QString &name = QStringLiteral("truncated.jpg"))
{
    QImage image(8, 8, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "JPEG");
    buffer.close();
    const QString path = QDir(dir).filePath(name);
    QFile file(path);
    file.open(QIODevice::WriteOnly);
    file.write(bytes.left(bytes.size() / 2));
    file.close();
    return path;
}

// Plain text saved with an image extension.
inline QString textAsImage(const QString &dir, const QString &name = QStringLiteral("text.jpg"))
{
    const QString path = QDir(dir).filePath(name);
    QFile file(path);
    file.open(QIODevice::WriteOnly);
    file.write("this is not an image\n");
    file.close();
    return path;
}

// Zero-byte file.
inline QString emptyFile(const QString &dir, const QString &name = QStringLiteral("empty.png"))
{
    const QString path = QDir(dir).filePath(name);
    QFile file(path);
    file.open(QIODevice::WriteOnly);
    file.close();
    return path;
}

} // namespace Fixtures
