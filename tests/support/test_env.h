#pragma once

// Hermetic test environment and the WAFFLE_TEST_MAIN / WAFFLE_CORE_TEST_MAIN
// entry points.
//
// Every test process gets its own temp root. HOME, XDG_CONFIG_HOME,
// XDG_DATA_HOME, XDG_CACHE_HOME and TMPDIR point inside it, APPDATA and
// QT_QPA_PLATFORMTHEME are unset, and $XDG_CONFIG_HOME/user-dirs.dirs makes
// Desktop/Pictures/Downloads resolve to folders under the temp HOME. Nothing a
// test does through Qt can reach the real home directory.

#include <QtGlobal>
#include <QApplication>
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QString>
#include <QTemporaryDir>
#include <QTest>

// RAII restore of one environment variable.
class EnvironmentRestorer {
public:
    explicit EnvironmentRestorer(const char *name)
        : m_name(name), m_oldValue(qgetenv(name)), m_hadValue(qEnvironmentVariableIsSet(name)) {}
    ~EnvironmentRestorer() { restore(); }

    EnvironmentRestorer(const EnvironmentRestorer &) = delete;
    EnvironmentRestorer &operator=(const EnvironmentRestorer &) = delete;

protected:
    void set(const QByteArray &value) { qputenv(m_name.constData(), value); }
    void unset() { qunsetenv(m_name.constData()); }

private:
    void restore()
    {
        if (m_hadValue) qputenv(m_name.constData(), m_oldValue);
        else qunsetenv(m_name.constData());
    }

    QByteArray m_name;
    QByteArray m_oldValue;
    bool m_hadValue;
};

// Sets an environment variable for the lifetime of the object.
class ScopedEnv : public EnvironmentRestorer {
public:
    ScopedEnv(const char *name, const QByteArray &value) : EnvironmentRestorer(name) { set(value); }
    ScopedEnv(const char *name, const QString &value) : EnvironmentRestorer(name) { set(value.toLocal8Bit()); }
};

// Unsets an environment variable for the lifetime of the object.
class ScopedEnvUnset : public EnvironmentRestorer {
public:
    explicit ScopedEnvUnset(const char *name) : EnvironmentRestorer(name) { unset(); }
};

// Restores the working directory on scope exit.
class ScopedCurrentDir {
public:
    explicit ScopedCurrentDir(const QString &dir) : m_old(QDir::currentPath()) { QDir::setCurrent(dir); }
    ~ScopedCurrentDir() { QDir::setCurrent(m_old); }
    ScopedCurrentDir(const ScopedCurrentDir &) = delete;
    ScopedCurrentDir &operator=(const ScopedCurrentDir &) = delete;

private:
    QString m_old;
};

class WaffleTestEnvironment {
public:
    WaffleTestEnvironment()
    {
        m_root.reset(new QTemporaryDir(QDir::tempPath() + QStringLiteral("/waffle-test-XXXXXX")));
        if (!m_root->isValid()) qFatal("could not create the test temp root");

        const QString root = m_root->path();
        const QString home = root + QStringLiteral("/home");
        const QString config = home + QStringLiteral("/.config");
        const QString data = home + QStringLiteral("/.local/share");
        const QString cache = home + QStringLiteral("/.cache");
        const QString tmp = root + QStringLiteral("/tmp");
        for (const QString &dir : {home, config, data, cache, tmp,
                                   home + QStringLiteral("/Desktop"),
                                   home + QStringLiteral("/Pictures"),
                                   home + QStringLiteral("/Downloads")}) {
            if (!QDir().mkpath(dir)) qFatal("could not create %s", qPrintable(dir));
        }

        // Makes QStandardPaths resolve Desktop/Pictures/Downloads inside the
        // temp HOME instead of the real one. Qt expands $HOME.
        QFile userDirs(config + QStringLiteral("/user-dirs.dirs"));
        if (!userDirs.open(QIODevice::WriteOnly | QIODevice::Text))
            qFatal("could not write user-dirs.dirs");
        userDirs.write("XDG_DESKTOP_DIR=\"$HOME/Desktop\"\n"
                       "XDG_DOWNLOAD_DIR=\"$HOME/Downloads\"\n"
                       "XDG_PICTURES_DIR=\"$HOME/Pictures\"\n");
        userDirs.close();

        qputenv("HOME", home.toLocal8Bit());
        qputenv("XDG_CONFIG_HOME", config.toLocal8Bit());
        qputenv("XDG_DATA_HOME", data.toLocal8Bit());
        qputenv("XDG_CACHE_HOME", cache.toLocal8Bit());
        qputenv("TMPDIR", tmp.toLocal8Bit());
        qunsetenv("APPDATA");
        qunsetenv("QT_QPA_PLATFORMTHEME");
#ifdef Q_OS_WIN
        qputenv("USERPROFILE", home.toLocal8Bit());
        qputenv("LOCALAPPDATA", data.toLocal8Bit());
        qputenv("TEMP", tmp.toLocal8Bit());
        qputenv("TMP", tmp.toLocal8Bit());
#endif
    }

    QString rootPath() const { return m_root->path(); }
    QString homePath() const { return rootPath() + QStringLiteral("/home"); }
    QString configPath() const { return homePath() + QStringLiteral("/.config"); }
    QString dataPath() const { return homePath() + QStringLiteral("/.local/share"); }
    QString cachePath() const { return homePath() + QStringLiteral("/.cache"); }
    QString tempPath() const { return rootPath() + QStringLiteral("/tmp"); }
    QString desktopPath() const { return homePath() + QStringLiteral("/Desktop"); }
    QString picturesPath() const { return homePath() + QStringLiteral("/Pictures"); }

private:
    QScopedPointer<QTemporaryDir> m_root;
};

inline WaffleTestEnvironment &waffleTestEnvironment()
{
    static WaffleTestEnvironment environment;
    return environment;
}

// Entry point for widget tests. Use instead of QTEST_MAIN.
#define WAFFLE_TEST_MAIN(TestClass)                                                        \
    int main(int argc, char *argv[])                                                        \
    {                                                                                      \
        waffleTestEnvironment();                                                           \
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);                       \
        QCoreApplication::setApplicationName(QStringLiteral("waffle"));                     \
        QApplication app(argc, argv);                                                       \
        TestClass testObject;                                                              \
        return QTest::qExec(&testObject, argc, argv);                                       \
    }

// Entry point for non-GUI tests. Use instead of QTEST_MAIN in QCoreApplication suites.
#define WAFFLE_CORE_TEST_MAIN(TestClass)                                                    \
    int main(int argc, char *argv[])                                                        \
    {                                                                                      \
        waffleTestEnvironment();                                                           \
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);                       \
        QCoreApplication::setApplicationName(QStringLiteral("waffle"));                     \
        QCoreApplication app(argc, argv);                                                   \
        TestClass testObject;                                                              \
        return QTest::qExec(&testObject, argc, argv);                                       \
    }
