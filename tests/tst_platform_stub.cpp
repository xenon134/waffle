// Compile-checks platform.cpp's "unsupported platform" branch on Linux.
//
// Q_OS_LINUX is undefined after every Qt header has been included, so the
// #elif in platform.cpp falls through to the stub branch. This TU includes
// platform.cpp directly and deliberately does NOT link waffle_core (that would
// duplicate the Platform symbols).

#include "support/test_env.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>

#undef Q_OS_LINUX

#include "../platform.h"

// The stub branch does not use the Windows/Linux-only helpers.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../platform.cpp"
#pragma GCC diagnostic pop

class TestPlatformStub : public QObject
{
    Q_OBJECT

private slots:
    void everyFunctionReturnsUnsupported();
};

void TestPlatformStub::everyFunctionReturnsUnsupported()
{
    QCOMPARE(Platform::openInEditor("x.png", QString()), QStringLiteral("unsupported platform"));
    QCOMPARE(Platform::openInEditor("x.png", QStringLiteral("gimp")), QStringLiteral("unsupported platform"));
    QCOMPARE(Platform::revealInFileManager("x.png"), QStringLiteral("unsupported platform"));

    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QString());
    QCOMPARE(outcome.status, Platform::DeleteOutcome::Error);
    QCOMPARE(outcome.message, QStringLiteral("unsupported platform"));

    QCOMPARE(Platform::defaultMagickPath(), QStringLiteral("magick"));
    QCOMPARE(Platform::defaultDeleteCommand(), QString());
    QCOMPARE(Platform::defaultEditorCommand(), QString());

    // Platform-independent behavior still works in the stub build.
    QVERIFY(Platform::isSupportedImageSuffix("png"));
    QVERIFY(!Platform::isSupportedImageSuffix("txt"));
    QVERIFY(!Platform::desktopDirectory().isEmpty());
}

WAFFLE_CORE_TEST_MAIN(TestPlatformStub)
#include "tst_platform_stub.moc"
