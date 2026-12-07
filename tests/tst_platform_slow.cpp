#include "platform.h"

#include "support/fake_tool.h"
#include "support/test_env.h"

#include <QDir>
#include <QElapsedTimer>
#include <QTemporaryDir>

// Long-timeout tests, labeled `slow` and excluded from `ctest -L fast`.
class TestPlatformSlow : public QObject
{
    Q_OBJECT

private slots:
#ifdef Q_OS_LINUX
    void reveal_dbusHangFallsBackToXdgOpen();
    void delete_overrideTimeout();
#endif
};

#ifdef Q_OS_LINUX

void TestPlatformSlow::reveal_dbusHangFallsBackToXdgOpen()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool dbus(bin.path(), "dbus-send");
    dbus.sleepSeconds(6); // the production wait is 5 s
    FakeTool xdg(bin.path(), "xdg-open");
    TestPath path(bin.path());

    const QString file = QDir(waffleTestEnvironment().tempPath()).filePath("photo.png");

    QElapsedTimer timer;
    timer.start();
    QCOMPARE(Platform::revealInFileManager(file), QString());
    const qint64 elapsed = timer.elapsed();

    QVERIFY2(elapsed >= 5000, qPrintable(QString("returned after %1 ms").arg(elapsed)));
    QTRY_COMPARE(xdg.callCount(), 1);
    QCOMPARE(xdg.calls().first(), QStringList{QFileInfo(file).absolutePath()});
}

void TestPlatformSlow::delete_overrideTimeout()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool tool(bin.path(), "fakedel");
    tool.sleepSeconds(31); // the production wait is 30 s
    TestPath path(bin.path());

    QElapsedTimer timer;
    timer.start();
    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QStringLiteral("fakedel"));
    const qint64 elapsed = timer.elapsed();

    QCOMPARE(outcome.status, Platform::DeleteOutcome::Error);
    QCOMPARE(outcome.message, QStringLiteral("Timed out"));
    QVERIFY2(elapsed >= 30000, qPrintable(QString("returned after %1 ms").arg(elapsed)));
}

#endif // Q_OS_LINUX

WAFFLE_CORE_TEST_MAIN(TestPlatformSlow)
#include "tst_platform_slow.moc"
