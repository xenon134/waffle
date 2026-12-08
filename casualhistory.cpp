#include "casualhistory.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>

#include <algorithm>

CasualHistory::CasualHistory(const QString &path)
    : m_path(path)
{
}

CasualHistory::LoadResult CasualHistory::load() const
{
    LoadResult result;
    QFile file(m_path);
    if (!file.exists()) return result;

    if (!file.open(QIODevice::ReadOnly)) {
        result.error = LoadError::CannotOpen;
        return result;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();

    if (parseError.error != QJsonParseError::NoError) {
        result.error = LoadError::Corrupt;
        result.parseError = parseError.errorString();
        return result;
    }

    result.raw = document.object();
    for (auto it = result.raw.begin(); it != result.raw.end(); ++it) {
        result.counts[QDir::toNativeSeparators(it.key())] = it.value().toInt();
    }
    return result;
}

QString CasualHistory::increment(const QString &file)
{
    QString status;
    const LoadResult loaded = load();
    if (loaded.error == LoadError::CannotOpen) status = QStringLiteral("Error: Cannot open log file.");
    if (loaded.error == LoadError::Corrupt) status = QStringLiteral("Error: Log file corrupted on read.");

    QJsonObject root = loaded.raw;
    const QString nativePath = QDir::toNativeSeparators(file);
    root[nativePath] = root[nativePath].toInt(0) + 1;

    if (!QDir().mkpath(QFileInfo(m_path).absolutePath())) {
        status = QStringLiteral("Error: Failed to create log directory.");
    } else {
        QFile fileHandle(m_path);
        if (fileHandle.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (fileHandle.write(QJsonDocument(root).toJson(QJsonDocument::Indented)) == -1) {
                status = QStringLiteral("Error: Failed to write to log file.");
            }
            fileHandle.close();
        } else {
            status = QStringLiteral("Error: Cannot open log file to save.");
        }
    }
    return status;
}

BrowsingOrder orderForBrowsing(const QStringList &files, const QMap<QString, int> &counts,
                               std::mt19937 &rng)
{
    std::map<int, QVector<QString>> bins;
    for (const QString &file : files) {
        bins[counts.value(QDir::toNativeSeparators(file), 0)].push_back(file);
    }

    BrowsingOrder order;
    QStringList stats;
    for (auto &bin : bins) {
        stats << QString("%1x%2").arg(bin.first).arg(bin.second.size());
        std::shuffle(bin.second.begin(), bin.second.end(), rng);
        for (const QString &file : bin.second) order.files << file;
    }
    order.stats = stats.join(QLatin1Char(' '));
    return order;
}
