#pragma once

#include <QPoint>
#include <QRect>
#include <QSettings>
#include <QSize>
#include <QString>
#include <QStringList>

// The single owner of waffle's INI configuration. Replaces the scattered
// QSettings use: one object per process, INI format, written back on close.
class AppConfig {
public:
    // Config file path: the WaffleImager_config environment variable wins even
    // when it is set to an empty value, otherwise <application dir>/config.ini.
    static QString resolvePath();

    explicit AppConfig(const QString &path);

    // Reads a key, falling back to `defaultValue` when the key is missing or
    // deliberately left empty (empty means "use the default"). Values are
    // trimmed.
    QString value(const QString &key, const QString &defaultValue = QString()) const;

    // Reads a semicolon-separated list: segments are trimmed, empty ones
    // dropped, and native separators converted to '/'. All-empty gives
    // `defaults`.
    QStringList pathList(const QString &key, const QStringList &defaults) const;

    // Typed getters that apply the platform defaults for empty values.
    QString magickPath() const;
    QString deleteCommand() const;
    QString editorCommand() const;
    // The user's picture library: a semicolon-separated list of pathnames
    // (image files and/or folders) loaded when launched with no arguments.
    // The legacy "casualDirectories" key is honored when "pictures_library"
    // is unset/empty; both empty fall back to the platform defaults.
    QStringList picturesLibrary() const;
    QStringList casualDirectories() const; // legacy alias for picturesLibrary()

    // Saved window geometry. Missing keys fall back to `fallbackPosition` and
    // `fallbackSize`; -1 values are kept as-is (the caller treats all four -1
    // as "start maximized").
    struct GeometryValues {
        int x;
        int y;
        int w;
        int h;
    };
    GeometryValues windowGeometry(const QPoint &fallbackPosition, const QSize &fallbackSize) const;
    void saveWindowGeometry(const QRect &geometry);
    void saveMaximizedGeometry();

    // Flushes pending writes to disk (only called on close).
    void sync();

private:
    QSettings m_settings;
};

// Every config key in one place. These names must never change.
namespace ConfigKeys {
inline constexpr const char *MagickPath = "magickPath";
inline constexpr const char *DeleteCommand = "deleteCommand";
inline constexpr const char *EditorCommand = "editorCommand";
inline constexpr const char *CasualDirectories = "casualDirectories"; // legacy, see picturesLibrary()
inline constexpr const char *PicturesLibrary = "pictures_library";
inline constexpr const char *WindowPosX = "WindowPosX";
inline constexpr const char *WindowPosY = "WindowPosY";
inline constexpr const char *Width = "Width";
inline constexpr const char *Height = "Height";
} // namespace ConfigKeys
