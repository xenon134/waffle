#include "appconfig.h"
#include "imageviewer.h"
#include "platform.h"
#include "startup.h"

#include "support/test_env.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QUuid>

namespace {

// Writes raw INI text to a unique file under the temp root and returns its path.
QString writeIniFile(const QByteArray &content)
{
    const QString path = QDir(waffleTestEnvironment().tempPath())
                             .filePath(QString("cfg-%1.ini").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) qFatal("could not write %s", qPrintable(path));
    file.write(content);
    file.close();
    return path;
}

// Writes values through QSettings (the same path production uses) and returns the file path.
QString writeSettings(const QList<QPair<QString, QVariant>> &values)
{
    const QString path = QDir(waffleTestEnvironment().tempPath())
                             .filePath(QString("cfg-%1.ini").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    {
        QSettings settings(path, QSettings::IniFormat);
        for (const auto &pair : values) settings.setValue(pair.first, pair.second);
        settings.sync();
    }
    return path;
}

} // namespace

class TestConfig : public QObject
{
    Q_OBJECT

private slots:
    // value lookup
    void configValue_data();
    void configValue();

    // path lists
    void configPathList_data();
    void configPathList();
    void configPathListKeyCaseSensitivity();
    void picturesLibraryPrecedence();

    // config path resolution
    void configPathResolution();

    // persistence through closeEvent
    void closeEventPersistsGeometry();
    void closeEventMaximizedPersistsMinusOnes();
    void closeEventKeepsUnrelatedKeysAndDropsComments();
    void closeEventUnwritablePathDoesNotCrash();
    void windowGeometryDefaults();

    // computeStartupGeometry
    void startupGeometry_data();
    void startupGeometry();
    void startupGeometryNarrowScreen();
};

// ---------------------------------------------------------------- configValue

void TestConfig::configValue_data()
{
    QTest::addColumn<QString>("ini");
    QTest::addColumn<QString>("key");
    QTest::addColumn<QString>("defaultValue");
    QTest::addColumn<QString>("expected");

    QTest::newRow("missing file") << QString() << "k" << "def" << "def";
    QTest::newRow("missing key") << "other=1\n" << "k" << "def" << "def";
    QTest::newRow("empty value") << "k=\n" << "k" << "def" << "def";
    QTest::newRow("whitespace-only value") << "k=   \n" << "k" << "def" << "def";
    QTest::newRow("surrounding whitespace trimmed") << "k=  hello  \n" << "k" << "def" << "hello";
    // Q16: a comma makes QSettings parse the value as a list; toString() is
    // then empty, so the value is silently treated as unset.
    QTest::newRow("comma value parsed as list") << "k=a,b\n" << "k" << "def" << "def";
}

void TestConfig::configValue()
{
    QFETCH(QString, ini);
    QFETCH(QString, key);
    QFETCH(QString, defaultValue);
    QFETCH(QString, expected);

    const QString path = ini.isNull() ? QDir(waffleTestEnvironment().tempPath()).filePath("never-written.ini")
                                     : writeIniFile(ini.toUtf8());
    AppConfig config(path);
    QCOMPARE(config.value(key, defaultValue), expected);
}

// ------------------------------------------------------------- configPathList

void TestConfig::configPathList_data()
{
    QTest::addColumn<QString>("raw");
    QTest::addColumn<QStringList>("defaults");
    QTest::addColumn<QStringList>("expected");

    const QStringList defaults{"def1", "def2"};
    QTest::newRow("semicolon separated") << "a;b;c" << defaults << QStringList({"a", "b", "c"});
    QTest::newRow("empty and whitespace segments dropped") << "a;;  ;b;" << defaults << QStringList({"a", "b"});
    QTest::newRow("trailing semicolon") << "a;b;" << defaults << QStringList({"a", "b"});
    QTest::newRow("single entry") << "solo" << defaults << QStringList({"solo"});
    QTest::newRow("all empty gives defaults") << ";;;" << defaults << defaults;
}

void TestConfig::configPathList()
{
    QFETCH(QString, raw);
    QFETCH(QStringList, defaults);
    QFETCH(QStringList, expected);

    const QString path = writeSettings({{"k", raw}});
    AppConfig config(path);
    QCOMPARE(config.pathList("k", defaults), expected);
}

void TestConfig::configPathListKeyCaseSensitivity()
{
    const QString path = writeSettings({{"Key", "x"}});
    AppConfig config(path);

    // Probe result: QSettings INI keys are case-sensitive on Unix.
    QCOMPARE(config.pathList("key", QStringList{"def"}), QStringList{"def"});
    QCOMPARE(config.pathList("Key", QStringList{"def"}), QStringList{"x"});
}

void TestConfig::picturesLibraryPrecedence()
{
    // pictures_library wins over the legacy casualDirectories key.
    {
        const QString path = writeSettings({{"pictures_library", "/a;/b.png"}, {"casualDirectories", "/legacy"}});
        AppConfig config(path);
        QCOMPARE(config.picturesLibrary(), QStringList({QStringLiteral("/a"), QStringLiteral("/b.png")}));
        QCOMPARE(config.casualDirectories(), config.picturesLibrary());
    }
    // Legacy key alone is still honored.
    {
        const QString path = writeSettings({{"casualDirectories", "/legacy"}});
        AppConfig config(path);
        QCOMPARE(config.picturesLibrary(), QStringList{QStringLiteral("/legacy")});
    }
    // Neither set: platform defaults.
    {
        const QString path = writeSettings({});
        AppConfig config(path);
        QCOMPARE(config.picturesLibrary(), Platform::defaultCasualDirectories());
    }
}

// ----------------------------------------------------------- resolveConfigPath

void TestConfig::configPathResolution()
{
    const QString appDirConfig = QCoreApplication::applicationDirPath() + "/config.ini";

    {
        ScopedEnvUnset unset("WaffleImager_config");
        QCOMPARE(AppConfig::resolvePath(), appDirConfig);
    }
    {
        ScopedEnv env("WaffleImager_config", QByteArray("/tmp/custom.ini"));
        QCOMPARE(AppConfig::resolvePath(), QStringLiteral("/tmp/custom.ini"));
    }
    {
        // Pinned: set-but-empty is still "set" - the empty path is used as-is.
        ScopedEnv env("WaffleImager_config", QByteArray());
        QVERIFY(qEnvironmentVariableIsSet("WaffleImager_config"));
        QCOMPARE(AppConfig::resolvePath(), QString());
    }
}

// ------------------------------------------------- closeEvent persistence

void TestConfig::closeEventPersistsGeometry()
{
    const QString path = writeIniFile("");
    AppConfig config_viewer(path);
    ImageViewer viewer(config_viewer);
    viewer.setGeometry(123, 45, 640, 480);
    viewer.show();
    QCoreApplication::processEvents();
    // The platform may adjust the position on show, so pin the contract:
    // closeEvent stores the geometry the window actually has.
    const QRect geometry(viewer.x(), viewer.y(), viewer.width(), viewer.height());
    viewer.close();

    QSettings settings(path, QSettings::IniFormat);
    QCOMPARE(settings.value("WindowPosX").toInt(), geometry.x());
    QCOMPARE(settings.value("WindowPosY").toInt(), geometry.y());
    QCOMPARE(settings.value("Width").toInt(), geometry.width());
    QCOMPARE(settings.value("Height").toInt(), geometry.height());
}

void TestConfig::closeEventMaximizedPersistsMinusOnes()
{
    const QString path = writeIniFile("");
    AppConfig config_viewer(path);
    ImageViewer viewer(config_viewer);
    viewer.showMaximized();
    QCoreApplication::processEvents();
    QVERIFY(viewer.isMaximized());
    viewer.close();

    QSettings settings(path, QSettings::IniFormat);
    QCOMPARE(settings.value("WindowPosX").toInt(), -1);
    QCOMPARE(settings.value("WindowPosY").toInt(), -1);
    QCOMPARE(settings.value("Width").toInt(), -1);
    QCOMPARE(settings.value("Height").toInt(), -1);
}

void TestConfig::closeEventKeepsUnrelatedKeysAndDropsComments()
{
    const QString path = writeIniFile("; a comment that QSettings will drop\nmagickPath=/some/magick\ndeleteCommand=rm\n");
    AppConfig config_viewer(path);
    ImageViewer viewer(config_viewer);
    viewer.setGeometry(10, 20, 300, 200);
    viewer.show();
    QCoreApplication::processEvents();
    viewer.close();

    QSettings settings(path, QSettings::IniFormat);
    QCOMPARE(settings.value("magickPath").toString(), QStringLiteral("/some/magick"));
    QCOMPARE(settings.value("deleteCommand").toString(), QStringLiteral("rm"));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    // Q16: QSettings rewrites the file, so comments are lost.
    QVERIFY(!QString::fromUtf8(file.readAll()).contains("a comment"));
}

void TestConfig::closeEventUnwritablePathDoesNotCrash()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    AppConfig config_viewer(QDir(dir.path()).filePath("config.ini"));
    ImageViewer viewer(config_viewer);
    viewer.setGeometry(1, 2, 300, 200);
    viewer.show();
    QCoreApplication::processEvents();
    viewer.close();
    QVERIFY(QFile::setPermissions(dir.path(),
                                  QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
}

void TestConfig::windowGeometryDefaults()
{
    // Missing keys fall back to the given position and size.
    const QString path = writeIniFile("");
    AppConfig config(path);
    const AppConfig::GeometryValues geometry = config.windowGeometry(QPoint(7, 9), QSize(1043, 600));
    QCOMPARE(geometry.x, 7);
    QCOMPARE(geometry.y, 9);
    QCOMPARE(geometry.w, 1043);
    QCOMPARE(geometry.h, 600);
}

// ------------------------------------------------------ computeStartupGeometry

void TestConfig::startupGeometry_data()
{
    QTest::addColumn<int>("x");
    QTest::addColumn<int>("y");
    QTest::addColumn<int>("w");
    QTest::addColumn<int>("h");
    QTest::addColumn<QRect>("available");
    QTest::addColumn<bool>("maximized");
    QTest::addColumn<QRect>("expected");

    const QRect screen(0, 0, 1920, 1080);
    QTest::newRow("all -1 means maximized") << -1 << -1 << -1 << -1 << screen << true << QRect();
    QTest::newRow("partial -1 is not maximized") << -1 << 0 << 800 << 600 << screen << false << QRect(-1, 0, 800, 600);
    QTest::newRow("default size") << 0 << 0 << 1043 << 600 << screen << false << QRect(0, 0, 1043, 600);
    QTest::newRow("minimum width") << 0 << 0 << 100 << 600 << screen << false << QRect(0, 0, 300, 600);
    QTest::newRow("minimum height") << 0 << 0 << 800 << 50 << screen << false << QRect(0, 0, 800, 200);
    QTest::newRow("maximum width") << 0 << 0 << 5000 << 600 << screen << false << QRect(0, 0, 1720, 600);
    QTest::newRow("maximum height") << 0 << 0 << 800 << 5000 << screen << false << QRect(0, 0, 800, 880);
    QTest::newRow("x too far left") << -500 << 0 << 800 << 600 << screen << false << QRect(-100, 0, 800, 600);
    QTest::newRow("x too far right") << 5000 << 0 << 800 << 600 << screen << false << QRect(1219, 0, 800, 600);
    QTest::newRow("y too far up") << 0 << -500 << 800 << 600 << screen << false << QRect(0, -100, 800, 600);
    QTest::newRow("y too far down") << 0 << 5000 << 800 << 600 << screen << false << QRect(0, 579, 800, 600);
    QTest::newRow("zero values clamp to minimums") << 0 << 0 << 0 << 0 << screen << false << QRect(0, 0, 300, 200);
    QTest::newRow("secondary-monitor position pulled to primary") << 2500 << 50 << 800 << 600 << screen << false
                     << QRect(1219, 50, 800, 600);
    // The clamp bounds follow the available rect's origin: with the rect at
    // (100,50) an x of -50 clamps to 0 (= left - 100), not to -50.
    QTest::newRow("available geometry with an offset") << -50 << 0 << 800 << 600 << QRect(100, 50, 1920, 1080)
                     << false << QRect(0, 0, 800, 600);
}

void TestConfig::startupGeometry()
{
    QFETCH(int, x);
    QFETCH(int, y);
    QFETCH(int, w);
    QFETCH(int, h);
    QFETCH(QRect, available);
    QFETCH(bool, maximized);
    QFETCH(QRect, expected);

    const StartupGeometry geometry = computeStartupGeometry(x, y, w, h, available);
    QCOMPARE(geometry.maximized, maximized);
    if (!maximized) QCOMPARE(geometry.rect, expected);
}

void TestConfig::startupGeometryNarrowScreen()
{
    // Q17: qBound(300, w, screenW-200) has min > max on screens narrower than
    // 500 px. In a debug build Q_ASSERT fires inside qBound, so this is only
    // exercised (and pinned) in release builds.
#ifdef QT_DEBUG
    QSKIP("qBound asserts when the available screen is narrower than 500 px");
#else
    const StartupGeometry geometry = computeStartupGeometry(0, 0, 1043, 600, QRect(0, 0, 400, 300));
    QVERIFY(!geometry.maximized);
    // qBound degenerates to the minimum (300 x 200) in a release build.
    QCOMPARE(geometry.rect, QRect(0, 0, 300, 200));
#endif
}

WAFFLE_TEST_MAIN(TestConfig)
#include "tst_config.moc"
