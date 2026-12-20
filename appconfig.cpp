#include "appconfig.h"

#include "platform.h"

#include <QCoreApplication>
#include <QDir>

AppConfig::AppConfig(const QString &path)
    : m_settings(path, QSettings::IniFormat)
{
}

QString AppConfig::resolvePath()
{
    // An explicitly set variable wins, even when it is set to an empty value
    // (the empty path is then used as-is).
    if (qEnvironmentVariableIsSet("WaffleImager_config")) {
        return qEnvironmentVariable("WaffleImager_config");
    }
    return QCoreApplication::applicationDirPath() + "/config.ini";
}

QString AppConfig::value(const QString &key, const QString &defaultValue) const
{
    const QString stored = m_settings.value(key).toString().trimmed();
    return stored.isEmpty() ? defaultValue : stored;
}

QStringList AppConfig::pathList(const QString &key, const QStringList &defaults) const
{
    const QString raw = value(key, QString());
    if (raw.isEmpty()) return defaults;
    QStringList paths;
    const QStringList parts = raw.split(';', Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const QString path = part.trimmed();
        if (!path.isEmpty()) paths << QDir::fromNativeSeparators(path);
    }
    return paths.isEmpty() ? defaults : paths;
}

QString AppConfig::magickPath() const
{
    return value(ConfigKeys::MagickPath, Platform::defaultMagickPath());
}

QString AppConfig::deleteCommand() const
{
    return value(ConfigKeys::DeleteCommand, Platform::defaultDeleteCommand());
}

QString AppConfig::editorCommand() const
{
    return value(ConfigKeys::EditorCommand, Platform::defaultEditorCommand());
}

QStringList AppConfig::picturesLibrary() const
{
    const QStringList library = pathList(ConfigKeys::PicturesLibrary, QStringList());
    if (!library.isEmpty()) return library;
    // Legacy key, kept so existing configs keep working untouched.
    return pathList(ConfigKeys::CasualDirectories, Platform::defaultCasualDirectories());
}

QStringList AppConfig::casualDirectories() const
{
    return picturesLibrary();
}

AppConfig::GeometryValues AppConfig::windowGeometry(const QPoint &fallbackPosition,
                                                    const QSize &fallbackSize) const
{
    return {m_settings.value(ConfigKeys::WindowPosX, fallbackPosition.x()).toInt(),
            m_settings.value(ConfigKeys::WindowPosY, fallbackPosition.y()).toInt(),
            m_settings.value(ConfigKeys::Width, fallbackSize.width()).toInt(),
            m_settings.value(ConfigKeys::Height, fallbackSize.height()).toInt()};
}

void AppConfig::saveWindowGeometry(const QRect &geometry)
{
    m_settings.setValue(ConfigKeys::WindowPosX, geometry.x());
    m_settings.setValue(ConfigKeys::WindowPosY, geometry.y());
    m_settings.setValue(ConfigKeys::Width, geometry.width());
    m_settings.setValue(ConfigKeys::Height, geometry.height());
}

void AppConfig::saveMaximizedGeometry()
{
    m_settings.setValue(ConfigKeys::WindowPosX, -1);
    m_settings.setValue(ConfigKeys::WindowPosY, -1);
    m_settings.setValue(ConfigKeys::Width, -1);
    m_settings.setValue(ConfigKeys::Height, -1);
}

void AppConfig::sync()
{
    m_settings.sync();
}
