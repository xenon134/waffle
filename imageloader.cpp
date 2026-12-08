#include "imageloader.h"

#include "appconfig.h"
#include "messages.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>

namespace {
// Proxy formats (decoded by ImageMagick, not Qt).
constexpr int HashChunkSize = 8192;
}

bool ImageLoader::needsProxy(const QString &suffix)
{
    static const QSet<QString> proxySuffixes = {"heic", "heif", "avif", "jp2", "j2k", "jpx"};
    return proxySuffixes.contains(suffix.toLower());
}

LoadResult ImageLoader::load(const QString &file, const AppConfig &config)
{
    const QFileInfo info(file);

    QString targetLoadPath = file;
    if (needsProxy(info.suffix())) {
        QFile source(file);
        if (!source.open(QIODevice::ReadOnly)) {
            return {QPixmap(), Messages::failedToOpenFile(info.fileName()), LoadResult::Status::OpenFailed};
        }

        QCryptographicHash hash(QCryptographicHash::Md5);
        while (!source.atEnd()) {
            hash.addData(source.read(HashChunkSize));
        }
        const QString hex = hash.result().toHex();

        const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        QDir().mkpath(tempDir);
        const QString tempPath = QDir(tempDir).filePath(hex + ".png");

        // An existing cache file is trusted as-is (Q10).
        if (!QFileInfo::exists(tempPath)) {
            const int rc = QProcess::execute(config.magickPath(), QStringList() << file << tempPath);
            if (rc != 0) {
                return {QPixmap(), Messages::failedToConvert(info.fileName()), LoadResult::Status::ConvertFailed};
            }
        }
        targetLoadPath = tempPath;
    }

    LoadResult result;
    if (!result.pixmap.load(targetLoadPath)) {
        result.error = Messages::failedToLoadImage(info.fileName());
        result.status = LoadResult::Status::DecodeFailed;
    }
    return result;
}
