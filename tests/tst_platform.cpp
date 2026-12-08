#include "imageformats.h"
#include "platform.h"

#include "support/fake_tool.h"
#include "support/test_env.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QUrl>

class TestPlatform : public QObject
{
    Q_OBJECT

private slots:
    void init();

    // isSupportedImageSuffix
    void supportedSuffixSet();
    void suffixIsCaseInsensitive();
    void suffixRejectsInvalid();
    void proxySuffixesAreSupported();

    // desktopDirectory
    void desktopDirectoryPrefersDesktop();
    void desktopDirectoryFallsBackToHome();
    void desktopDirectoryIsNeverEmpty();

    // defaultCasualDirectories
    void defaultCasualDirectories();

    // defaultMagickPath
    void defaultMagickPath_data();
    void defaultMagickPath();

#ifdef Q_OS_LINUX
    void linuxDefaultsAreEmpty();

    // openInEditor
    void openInEditor_overrideWithArguments();
    void openInEditor_quotedProgramWithSpace();
    void openInEditor_whitespaceOnlyFallsBackToXdgOpen();
    void openInEditor_missingXdgOpen();
    void openInEditor_missingProgram();
    void openInEditor_twoQuoteCharacters();
    void openInEditor_specialFileNames_data();
    void openInEditor_specialFileNames();

    // revealInFileManager
    void reveal_dbusSucceedsAndXdgOpenIsNotCalled();
    void reveal_percentEncodedUrl();
    void reveal_relativeInputBecomesAbsolute();
    void reveal_dbusFailsFallsBackToXdgOpen();
    void reveal_dbusAbsentFallsBackToXdgOpen();
    void reveal_bothAbsent();

    // deleteFile
    void delete_overrideSuccess();
    void delete_overrideExitCode();
    void delete_overrideMissingProgram();
    void delete_overrideCrash();
    void delete_overrideWithArguments();
    void delete_overrideWinsOverGio();
    void delete_gioSucceeds();
    void delete_gioFailsTrashPutSucceeds();
    void delete_gioAbsentTrashPutSucceeds();
    void delete_bothFail();
    void delete_bothAbsent();
    void delete_nonexistentFile();
#endif

#ifdef Q_OS_WIN
    void windowsDefaults();
#endif
};

void TestPlatform::init()
{
    // Tests that remove the Desktop folder restore it; make sure of it here too.
    QDir().mkpath(waffleTestEnvironment().desktopPath());
}

// --------------------------------------------------------- isSupportedImageSuffix

void TestPlatform::supportedSuffixSet()
{
    // Hard-coded from the documented behavior, not derived from production.
    // The plan predicted 35 entries; the code has 34 (recorded in tests/README.md).
    const QStringList expected{
        "jpg", "jpeg", "jpe", "jfif", "png", "gif", "webp", "bmp", "dib", "ico", "tiff", "tif",
        "svg", "svgz", "heic", "heif", "avif", "tga", "psd", "dng", "hdr", "exr", "jp2", "j2k",
        "jpx", "jpm", "mj2", "pnm", "pbm", "pgm", "ppm", "xbm", "xpm", "dds"};
    QCOMPARE(expected.size(), 34);
    for (const QString &suffix : expected)
        QVERIFY2(isSupportedImageSuffix(suffix), qPrintable(suffix));
}

void TestPlatform::suffixIsCaseInsensitive()
{
    QVERIFY(isSupportedImageSuffix("PNG"));
    QVERIFY(isSupportedImageSuffix("JpG"));
    QVERIFY(isSupportedImageSuffix("HeIc"));
    QVERIFY(isSupportedImageSuffix("DDS"));
}

void TestPlatform::suffixRejectsInvalid()
{
    QVERIFY(!isSupportedImageSuffix(".jpg"));
    QVERIFY(!isSupportedImageSuffix(QString()));
    QVERIFY(!isSupportedImageSuffix("txt"));
    QVERIFY(!isSupportedImageSuffix(" jpg  "));
    QVERIFY(!isSupportedImageSuffix("jp g"));
    QVERIFY(!isSupportedImageSuffix("pngx"));
}

void TestPlatform::proxySuffixesAreSupported()
{
    // The proxy list must be a subset of the supported list (imageformats).
    for (const char *suffix : {"heic", "heif", "avif", "jp2", "j2k", "jpx"})
        QVERIFY2(isSupportedImageSuffix(QLatin1String(suffix)), suffix);
    QVERIFY(needsProxy("HEIC"));
    QVERIFY(!needsProxy("png"));
}

// --------------------------------------------------------------- desktopDirectory

void TestPlatform::desktopDirectoryPrefersDesktop()
{
    QVERIFY(QFileInfo(waffleTestEnvironment().desktopPath()).isDir());
    QCOMPARE(Platform::desktopDirectory(), waffleTestEnvironment().desktopPath());
}

void TestPlatform::desktopDirectoryFallsBackToHome()
{
    const QString desktop = waffleTestEnvironment().desktopPath();
    QVERIFY(QDir(desktop).removeRecursively());
    QCOMPARE(Platform::desktopDirectory(), waffleTestEnvironment().homePath());
    QVERIFY(QDir().mkpath(desktop));
}

void TestPlatform::desktopDirectoryIsNeverEmpty()
{
    QVERIFY(!Platform::desktopDirectory().isEmpty());
    QVERIFY(QFileInfo(Platform::desktopDirectory()).isDir());
}

// -------------------------------------------------------- defaultCasualDirectories

void TestPlatform::defaultCasualDirectories()
{
#ifdef Q_OS_WIN
    QCOMPARE(Platform::defaultCasualDirectories(),
             QStringList{QStringLiteral("D:/deep/Pictures"), QStringLiteral("D:/deep/Pictures/memes")});
#else
    const QString pictures = waffleTestEnvironment().picturesPath();
    const QStringList expected{pictures, pictures + QStringLiteral("/memes")};
    QCOMPARE(Platform::defaultCasualDirectories(), expected);
#endif
}

// ---------------------------------------------------------------- defaultMagickPath

void TestPlatform::defaultMagickPath_data()
{
    QTest::addColumn<QStringList>("tools");
    QTest::addColumn<QString>("expectedTool"); // empty means the literal "magick"

    QTest::newRow("magick only") << QStringList{"magick"} << "magick";
    QTest::newRow("convert only") << QStringList{"convert"} << "convert";
    QTest::newRow("both prefers magick") << QStringList{"magick", "convert"} << "magick";
    QTest::newRow("neither gives literal magick") << QStringList{} << "";
}

void TestPlatform::defaultMagickPath()
{
#ifdef Q_OS_LINUX
    QFETCH(QStringList, tools);
    QFETCH(QString, expectedTool);

    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    for (const QString &tool : tools) FakeTool(bin.path(), tool);
    TestPath path(bin.path());

    if (expectedTool.isEmpty()) {
        QCOMPARE(Platform::defaultMagickPath(), QStringLiteral("magick"));
    } else {
        QCOMPARE(Platform::defaultMagickPath(), QDir(bin.path()).filePath(expectedTool));
    }
#else
    QSKIP("PATH-based executable resolution is exercised on Linux");
#endif
}

#ifdef Q_OS_LINUX

void TestPlatform::linuxDefaultsAreEmpty()
{
    QCOMPARE(Platform::defaultDeleteCommand(), QString());
    QCOMPARE(Platform::defaultEditorCommand(), QString());
}

// --------------------------------------------------------------------- openInEditor

void TestPlatform::openInEditor_overrideWithArguments()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool editor(bin.path(), "fakeed");
    TestPath path(bin.path());

    const QString file = QStringLiteral("/tmp/does not need to exist.png");
    QCOMPARE(Platform::openInEditor(file, QStringLiteral("fakeed --new-instance")), QString());

    QTRY_COMPARE(editor.callCount(), 1);
    // argv excludes the program name itself.
    const QStringList expected{"--new-instance", file};
    QCOMPARE(editor.calls().first(), expected);
}

void TestPlatform::openInEditor_quotedProgramWithSpace()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    const QString spacedDir = QDir(bin.path()).filePath(QStringLiteral("space dir"));
    QVERIFY(QDir().mkpath(spacedDir));
    FakeTool editor(spacedDir, "fakeed");
    TestPath path(spacedDir);

    QCOMPARE(Platform::openInEditor("f.png", QString("\"%1\" --flag").arg(editor.path())), QString());

    QTRY_COMPARE(editor.callCount(), 1);
    const QStringList expected{"--flag", "f.png"};
    QCOMPARE(editor.calls().first(), expected);
}

void TestPlatform::openInEditor_whitespaceOnlyFallsBackToXdgOpen()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool xdg(bin.path(), "xdg-open");
    TestPath path(bin.path());

    QCOMPARE(Platform::openInEditor("f.png", "   "), QString());

    QTRY_COMPARE(xdg.callCount(), 1);
    QCOMPARE(xdg.calls().first(), QStringList{"f.png"});
}

void TestPlatform::openInEditor_missingXdgOpen()
{
    QTemporaryDir emptyBin;
    QVERIFY(emptyBin.isValid());
    TestPath path(emptyBin.path());
    QCOMPARE(Platform::openInEditor("f.png", QString()), QStringLiteral("Could not launch xdg-open"));
}

void TestPlatform::openInEditor_missingProgram()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    TestPath path(bin.path());
    QCOMPARE(Platform::openInEditor("f.png", "no-such-editor"), QStringLiteral("Could not launch no-such-editor"));
}

void TestPlatform::openInEditor_twoQuoteCharacters()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    TestPath path(bin.path());
    // Probed: QProcess::splitCommand("\"\"") returns an empty list.
    QCOMPARE(Platform::openInEditor("f.png", "\"\""), QStringLiteral("editorCommand is empty"));
}

void TestPlatform::openInEditor_specialFileNames_data()
{
    QTest::addColumn<QString>("fileName");
    QTest::newRow("space") << QStringLiteral("with space.png");
    QTest::newRow("unicode") << QString::fromUtf8("naïve ünïcode.png");
    QTest::newRow("single quote") << QStringLiteral("it's.png");
    QTest::newRow("double quote") << QStringLiteral("say \"hi\".png");
    QTest::newRow("semicolon") << QStringLiteral("a;b.png");
    QTest::newRow("dollar command") << QStringLiteral("$(touch pwned).png");
    QTest::newRow("leading dash") << QStringLiteral("-leading-dash.png");
}

void TestPlatform::openInEditor_specialFileNames()
{
    QFETCH(QString, fileName);
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool editor(bin.path(), "fakeed");
    TestPath path(bin.path());

    QCOMPARE(Platform::openInEditor(fileName, QStringLiteral("fakeed")), QString());
    QTRY_COMPARE(editor.callCount(), 1);
    // Exactly one argv element, unchanged - no shell splitting.
    QCOMPARE(editor.calls().first(), QStringList{fileName});
}

// ------------------------------------------------------------- revealInFileManager

void TestPlatform::reveal_dbusSucceedsAndXdgOpenIsNotCalled()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool dbus(bin.path(), "dbus-send");
    FakeTool xdg(bin.path(), "xdg-open");
    TestPath path(bin.path());

    const QString file = QDir(waffleTestEnvironment().tempPath()).filePath("photo.png");
    QCOMPARE(Platform::revealInFileManager(file), QString());

    QCOMPARE(dbus.callCount(), 1);
    QCOMPARE(xdg.callCount(), 0);

    const QString url = QUrl::fromLocalFile(QFileInfo(file).absoluteFilePath()).toString();
    const QStringList expected{"--session", "--dest=org.freedesktop.FileManager1", "--type=method_call",
                               "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1.ShowItems",
                               "array:string:" + url, "string:"};
    QCOMPARE(dbus.calls().first(), expected);
}

void TestPlatform::reveal_percentEncodedUrl()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool dbus(bin.path(), "dbus-send");
    TestPath path(bin.path());

    const QString file = QDir(waffleTestEnvironment().tempPath()).filePath(QString::fromUtf8("a b#c%d ü.png"));
    QCOMPARE(Platform::revealInFileManager(file), QString());
    QCOMPARE(dbus.callCount(), 1);

    // Corrected against the code: QUrl::toString() is the "pretty" form - spaces
    // and non-ASCII stay literal; only characters that are structurally
    // significant in a URL ('#' fragment, '%' escape) are percent-encoded.
    const QString url = QUrl::fromLocalFile(QFileInfo(file).absoluteFilePath()).toString();
    QVERIFY2(url.contains(QString::fromUtf8("a b")), qPrintable(url));
    QVERIFY2(url.contains(QString::fromUtf8("ü")), qPrintable(url));
    QVERIFY2(url.contains(QLatin1String("%23")), qPrintable(url));
    QVERIFY2(url.contains(QLatin1String("%25")), qPrintable(url));
    QCOMPARE(dbus.calls().first().at(5), "array:string:" + url);
}

void TestPlatform::reveal_relativeInputBecomesAbsolute()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool dbus(bin.path(), "dbus-send");
    TestPath path(bin.path());
    ScopedCurrentDir cwd(waffleTestEnvironment().tempPath());

    QCOMPARE(Platform::revealInFileManager("relative.png"), QString());
    QCOMPARE(dbus.callCount(), 1);

    const QString expectedUrl =
        QUrl::fromLocalFile(QDir(waffleTestEnvironment().tempPath()).absoluteFilePath("relative.png")).toString();
    QCOMPARE(dbus.calls().first().at(5), "array:string:" + expectedUrl);
}

void TestPlatform::reveal_dbusFailsFallsBackToXdgOpen()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool dbus(bin.path(), "dbus-send");
    dbus.exitCode(1);
    FakeTool xdg(bin.path(), "xdg-open");
    TestPath path(bin.path());

    const QString file = QDir(waffleTestEnvironment().tempPath()).filePath("photo.png");
    QCOMPARE(Platform::revealInFileManager(file), QString());

    QCOMPARE(dbus.callCount(), 1);
    QTRY_COMPARE(xdg.callCount(), 1);
    QCOMPARE(xdg.calls().first(), QStringList{QFileInfo(file).absolutePath()});
}

void TestPlatform::reveal_dbusAbsentFallsBackToXdgOpen()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool xdg(bin.path(), "xdg-open");
    TestPath path(bin.path());

    const QString file = QDir(waffleTestEnvironment().tempPath()).filePath("photo.png");
    QCOMPARE(Platform::revealInFileManager(file), QString());
    QTRY_COMPARE(xdg.callCount(), 1);
    QCOMPARE(xdg.calls().first(), QStringList{QFileInfo(file).absolutePath()});
}

void TestPlatform::reveal_bothAbsent()
{
    QTemporaryDir emptyBin;
    QVERIFY(emptyBin.isValid());
    TestPath path(emptyBin.path());
    QCOMPARE(Platform::revealInFileManager("photo.png"), QStringLiteral("Could not launch xdg-open"));
}

// ----------------------------------------------------------------------- deleteFile

void TestPlatform::delete_overrideSuccess()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool tool(bin.path(), "fakedel");
    TestPath path(bin.path());

    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QStringLiteral("fakedel"));
    QCOMPARE(outcome.status, Platform::DeleteOutcome::Deleted);
    QVERIFY(outcome.message.isEmpty());
    QCOMPARE(tool.calls().first(), QStringList{"x.png"});
}

void TestPlatform::delete_overrideExitCode()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool tool(bin.path(), "fakedel");
    tool.exitCode(3);
    TestPath path(bin.path());

    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QStringLiteral("fakedel"));
    QCOMPARE(outcome.status, Platform::DeleteOutcome::Error);
    QCOMPARE(outcome.message, QStringLiteral("Exit code 3"));
}

void TestPlatform::delete_overrideMissingProgram()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    TestPath path(bin.path());

    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QStringLiteral("no-such-del"));
    QCOMPARE(outcome.status, Platform::DeleteOutcome::Error);
    QCOMPARE(outcome.message, QStringLiteral("Exe not found!"));
}

void TestPlatform::delete_overrideCrash()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool tool(bin.path(), "fakedel");
    tool.crash();
    TestPath path(bin.path());

    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QStringLiteral("fakedel"));
    QCOMPARE(outcome.status, Platform::DeleteOutcome::Error);
    QCOMPARE(outcome.message, QStringLiteral("Crashed"));
}

void TestPlatform::delete_overrideWithArguments()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool tool(bin.path(), "fakedel");
    TestPath path(bin.path());

    // Q16: deleteCommand is not split into arguments, unlike editorCommand.
    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QStringLiteral("fakedel --flag"));
    QCOMPARE(outcome.status, Platform::DeleteOutcome::Error);
    QCOMPARE(outcome.message, QStringLiteral("Exe not found!"));
    QCOMPARE(tool.callCount(), 0);
}

void TestPlatform::delete_overrideWinsOverGio()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool gio(bin.path(), "gio");
    FakeTool tool(bin.path(), "fakedel");
    TestPath path(bin.path());

    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QStringLiteral("fakedel"));
    QCOMPARE(outcome.status, Platform::DeleteOutcome::Deleted);
    QCOMPARE(gio.callCount(), 0);
}

void TestPlatform::delete_gioSucceeds()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool gio(bin.path(), "gio");
    TestPath path(bin.path());

    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QString());
    QCOMPARE(outcome.status, Platform::DeleteOutcome::Deleted);
    QCOMPARE(gio.calls().first(), QStringList({"trash", "x.png"}));
}

void TestPlatform::delete_gioFailsTrashPutSucceeds()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool gio(bin.path(), "gio");
    gio.exitCode(1);
    FakeTool trashPut(bin.path(), "trash-put");
    TestPath path(bin.path());

    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QString());
    QCOMPARE(outcome.status, Platform::DeleteOutcome::Deleted);
    QCOMPARE(gio.callCount(), 1);
    QCOMPARE(trashPut.callCount(), 1);
    QCOMPARE(FakeTool::callOrder(bin.path()), QStringList({"gio", "trash-put"}));
}

void TestPlatform::delete_gioAbsentTrashPutSucceeds()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool trashPut(bin.path(), "trash-put");
    TestPath path(bin.path());

    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QString());
    QCOMPARE(outcome.status, Platform::DeleteOutcome::Deleted);
    QCOMPARE(trashPut.calls().first(), QStringList{"x.png"});
}

void TestPlatform::delete_bothFail()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool gio(bin.path(), "gio");
    gio.exitCode(1);
    FakeTool trashPut(bin.path(), "trash-put");
    trashPut.exitCode(1);
    TestPath path(bin.path());

    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QString());
    QCOMPARE(outcome.status, Platform::DeleteOutcome::TrashUnavailable);
}

void TestPlatform::delete_bothAbsent()
{
    QTemporaryDir emptyBin;
    QVERIFY(emptyBin.isValid());
    TestPath path(emptyBin.path());

    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QString());
    QCOMPARE(outcome.status, Platform::DeleteOutcome::TrashUnavailable);
}

void TestPlatform::delete_nonexistentFile()
{
    // Q18: no existence check - a missing file also ends in TrashUnavailable.
    QTemporaryDir emptyBin;
    QVERIFY(emptyBin.isValid());
    TestPath path(emptyBin.path());

    const Platform::DeleteOutcome outcome =
        Platform::deleteFile(QDir(waffleTestEnvironment().tempPath()).filePath("missing.png"), QString());
    QCOMPARE(outcome.status, Platform::DeleteOutcome::TrashUnavailable);
}

#endif // Q_OS_LINUX

#ifdef Q_OS_WIN

void TestPlatform::windowsDefaults()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool explorer(bin.path(), "explorer.exe");
    TestPath path(bin.path());

    QCOMPARE(Platform::defaultEditorCommand(), QString());
    QCOMPARE(Platform::defaultMagickPath(),
             QStringLiteral("C:\\Program Files\\ImageMagick-7.1.1-Q16-HDRI\\magick.exe"));
    QCOMPARE(Platform::defaultDeleteCommand(), QStringLiteral("delet.exe"));

    const QString file = QDir(waffleTestEnvironment().tempPath()).filePath("photo.png");
    QCOMPARE(Platform::revealInFileManager(file), QString());
    QTRY_COMPARE(explorer.callCount(), 1);
    QCOMPARE(explorer.calls().first(), QStringList{"/select," + QDir::toNativeSeparators(file)});
}

#endif // Q_OS_WIN

WAFFLE_CORE_TEST_MAIN(TestPlatform)
#include "tst_platform.moc"
