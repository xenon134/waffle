#include "startup.h"

#include "imagelist.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#include <algorithm>

QString resolveConfigPath()
{
    // An explicitly set variable wins, even when it is set to an empty
    // value (the empty path is then used as-is).
    if (qEnvironmentVariableIsSet("WaffleImager_config")) {
        return qEnvironmentVariable("WaffleImager_config");
    }
    return QCoreApplication::applicationDirPath() + "/config.ini";
}

QStringList resolveStartupImages(const QStringList &args)
{
    if (args.size() == 1) { // single argument - could be a file or a directory
        const QString path = args.first();
        QFileInfo checkFile(path);
        if (checkFile.isDir()) {
            return listImageFiles(path);
        } else {
            // Load all images from the parent folder, but keep the original file first
            QFileInfo fi(path);
            QString parentDir = fi.absolutePath();
            QString absPath = fi.absoluteFilePath();
            QStringList images = listImageFiles(parentDir);

            int idx = -1;
            for (int i = 0; i < images.size(); ++i) {
                if (QString::compare(images[i], absPath, Qt::CaseInsensitive) == 0) {
                    idx = i;
                    break;
                }
            }

            if (idx > 0) {
                std::swap(images[0], images[idx]);
            } else if (idx == -1) {
                // warn that the provided file was not found in the parent directory listing (could be due to unsupported extension)
                qWarning("Provided file not found in parent directory listing: %s", qPrintable(absPath));
            }
            return images;
        }
    } else if (args.size() > 1) {
        return args;
    }
    return QStringList();
}

StartupGeometry computeStartupGeometry(int x, int y, int w, int h, const QRect &available)
{
    if (x == -1 && y == -1 && w == -1 && h == -1) {
        return {true, QRect()};
    }

    w = qBound(300, w, available.width() - 200);  // Constrain width and height
    h = qBound(200, h, available.height() - 200);
    // Constrain position x and y
    x = qBound(available.left() - 100, x, available.right() + 100 - w);
    y = qBound(available.top() - 100, y, available.bottom() + 100 - h);

    return {false, QRect(x, y, w, h)};
}
