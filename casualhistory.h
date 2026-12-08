#pragma once

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

#include <map>
#include <random>

// View-count history for casual browsing: a JSON object mapping the image's
// native path to how often it was shown.
class CasualHistory {
public:
    enum class LoadError { None, CannotOpen, Corrupt };

    struct LoadResult {
        QJsonObject raw;                  // the parsed object (empty on error)
        QMap<QString, int> counts;         // native path -> count
        LoadError error = LoadError::None;
        QString parseError;               // QJsonParseError text when Corrupt
    };

    explicit CasualHistory(const QString &path);

    // Reads and parses the file. A missing file is not an error.
    LoadResult load() const;

    // load(), bump the count of `file` (native path) by one and rewrite the
    // whole file. Returns the last error message in the per-view wording, or
    // an empty string on success. A corrupt file is overwritten (Q11).
    QString increment(const QString &file);

    QString path() const { return m_path; }

private:
    QString m_path;
};

struct BrowsingOrder {
    QStringList files;
    QString stats; // "<count>x<files>" per bin, ascending count, space-joined
};

// Pure ordering: bins by ascending view count (missing = 0), shuffles inside
// each bin with `rng`, and reports the bin sizes for the status label.
BrowsingOrder orderForBrowsing(const QStringList &files, const QMap<QString, int> &counts,
                               std::mt19937 &rng);
