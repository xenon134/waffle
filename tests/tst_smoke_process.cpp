#include "support/fixtures.h"
#include "support/test_env.h"

#include <QDir>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

// Starts the real waffle executable offscreen and checks it stays alive.
class TestSmokeProcess : public QObject
{
    Q_OBJECT

private slots:
    void staysAlive_data();
    void staysAlive();
};

void TestSmokeProcess::staysAlive_data()
{
    QTest::addColumn<QString>("kind");
    QTest::newRow("fixture folder") << "folder";
    QTest::newRow("nonexistent.png") << "nonexistent";
    QTest::newRow("empty folder") << "empty";
    QTest::newRow("no arguments (casual mode)") << "casual";
}

void TestSmokeProcess::staysAlive()
{
    QFETCH(QString, kind);
    const QString binary = qEnvironmentVariable("WAFFLE_BINARY");
    QVERIFY2(!binary.isEmpty(), "WAFFLE_BINARY is set by CTest");
    QVERIFY2(QFileInfo(binary).isExecutable(), qPrintable(binary));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QStringList args;
    if (kind == "folder") {
        Fixtures::quadrantPng(dir.path());
        args << dir.path();
    } else if (kind == "nonexistent") {
        args << QDir(dir.path()).filePath("nonexistent.png");
    } else if (kind == "empty") {
        QVERIFY(QDir(dir.path()).mkdir("empty-dir"));
        args << QDir(dir.path()).filePath("empty-dir");
    } else { // casual mode: no arguments
        Fixtures::quadrantPng(dir.path());
    }

    const QString configPath = QDir(dir.path()).filePath("config.ini");
    QSettings settings(configPath, QSettings::IniFormat);
    if (kind == "casual") settings.setValue("casualDirectories", dir.path());
    settings.sync();

    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert("QT_QPA_PLATFORM", "offscreen");
    environment.insert("WaffleImager_config", configPath);
    process.setProcessEnvironment(environment);
    process.start(binary, args);

    QVERIFY2(process.waitForStarted(10000), qPrintable(process.errorString()));
    QTest::qWait(1500);
    QCOMPARE(process.state(), QProcess::Running);

    process.terminate();
    QVERIFY(process.waitForFinished(10000));
}

WAFFLE_TEST_MAIN(TestSmokeProcess)
#include "tst_smoke_process.moc"
