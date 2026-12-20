#include "imagelist.h"

#include "imageformats.h"

#include <QDir>
#include <QFileInfo>

QStringList listImageFiles(const QString &path) {
    QStringList args;
    QDir dir(path);
    // Filter by suffix ourselves instead of using a glob list: QDir globs are
    // case-sensitive on Linux, so an "*.jpg" filter would miss "IMG_0001.JPG".
    const QFileInfoList list = dir.entryInfoList(QDir::Files);
    for (const QFileInfo &fileInfo : list) {
        if (isSupportedImageSuffix(fileInfo.suffix())) {
            args << fileInfo.absoluteFilePath();
        }
    }
    return args;
}

QStringList expandPictureLibraryPaths(const QStringList &paths) {
    QStringList result;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (info.isDir()) {
            result << listImageFiles(path);
        } else if (info.isFile() && isSupportedImageSuffix(info.suffix())) {
            result << info.absoluteFilePath();
        }
    }
    return result;
}
