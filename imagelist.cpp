#include "imagelist.h"

#include "platform.h"

#include <QDir>
#include <QFileInfo>

QStringList listImageFiles(const QString &path) {
    QStringList args;
    QDir dir(path);
    // Filter by suffix ourselves instead of using a glob list: QDir globs are
    // case-sensitive on Linux, so an "*.jpg" filter would miss "IMG_0001.JPG".
    const QFileInfoList list = dir.entryInfoList(QDir::Files);
    for (const QFileInfo &fileInfo : list) {
        if (Platform::isSupportedImageSuffix(fileInfo.suffix())) {
            args << fileInfo.absoluteFilePath();
        }
    }
    return args;
}
