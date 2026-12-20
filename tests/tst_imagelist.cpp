#include "imagelist.h"
#include "startup.h"

#include "support/test_env.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

namespace {

// Creates `name` inside `dir` with some content and returns its absolute path.
QString makeFile(const QString &dir, const QString &name, const QByteArray &content = QByteArray("x"))
{
    const QString path = QDir(dir).filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) qFatal("could not create %s", qPrintable(path));
    file.write(content);
    file.close();
    return path;
}

// Absolute paths of the given file names inside `dir`.
QStringList absolutePaths(const QString &dir, const QStringList &names)
{
    QStringList paths;
    for (const QString &name : names) paths << QDir(dir).absoluteFilePath(name);
    return paths;
}

} // namespace

class TestImageList : public QObject
{
    Q_OBJECT

private slots:
    // ---- listImageFiles ----
    void emptyDirectory();
    void nonexistentDirectory();
    void mixedSupportedAndUnsupported();
    void upperCaseExtension();
    void noExtensionExcluded();
    void trailingDotExcluded();
    void multiDotNameUsesLastSuffix();
    void hiddenFilesExcluded();
    void directoryNamedLikeImageExcluded();
    void symlinks();
    void sortOrder();
    void returnsAbsolutePathsForRelativeInput();
    void unicodeAndSpaceNames();
    void nonRecursive();
    void fiveThousandFilesUnderTwoSeconds();
    void realTestfilesDirectory();
    void expandLibraryFilesDirsAndMissing();
    void expandLibrarySkipsUnsupportedAndKeepsDuplicates();

    // ---- resolveStartupImages ----
    void noArgumentsGivesEmpty();
    void directoryArgumentListsImages();
    void directoryArgumentWithNoImagesGivesEmpty();
    void fileArgumentIsSwappedToFront();
    void firstFileLeavesOrderUnchanged();
    void unsupportedFileWarnsAndReturnsFolderListing();
    void nonexistentFileInExistingDirWarns();
    void nonexistentDirectoryGivesEmpty();
    void relativePathAndTrailingSlash();
    void caseInsensitiveFirstMatchWins();
    void multipleArgumentsAreUsedVerbatim();
};

// ---------------------------------------------------------------- listImageFiles

void TestImageList::emptyDirectory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QCOMPARE(listImageFiles(dir.path()), QStringList());
}

void TestImageList::nonexistentDirectory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QCOMPARE(listImageFiles(QDir(dir.path()).filePath("does-not-exist")), QStringList());
}

void TestImageList::mixedSupportedAndUnsupported()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "a.png");
    makeFile(dir.path(), "b.txt");
    makeFile(dir.path(), "c.jpg");
    makeFile(dir.path(), "d.mp4");
    QCOMPARE(listImageFiles(dir.path()), absolutePaths(dir.path(), {"a.png", "c.jpg"}));
}

void TestImageList::upperCaseExtension()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "UPPER.PNG");
    makeFile(dir.path(), "Mixed.JpEg");
    QCOMPARE(listImageFiles(dir.path()), absolutePaths(dir.path(), {"Mixed.JpEg", "UPPER.PNG"}));
}

void TestImageList::noExtensionExcluded()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "README");
    makeFile(dir.path(), "image");
    QCOMPARE(listImageFiles(dir.path()), QStringList());
}

void TestImageList::trailingDotExcluded()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "photo.jpg.");
    QCOMPARE(listImageFiles(dir.path()), QStringList());
}

void TestImageList::multiDotNameUsesLastSuffix()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "archive.tar.jpg");
    QCOMPARE(listImageFiles(dir.path()), absolutePaths(dir.path(), {"archive.tar.jpg"}));
}

void TestImageList::hiddenFilesExcluded()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), ".hidden.png");
    makeFile(dir.path(), "visible.png");
    QCOMPARE(listImageFiles(dir.path()), absolutePaths(dir.path(), {"visible.png"}));
}

void TestImageList::directoryNamedLikeImageExcluded()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QDir(dir.path()).mkdir("folder.jpg"));
    QCOMPARE(listImageFiles(dir.path()), QStringList());
}

void TestImageList::symlinks()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString target = makeFile(dir.path(), "target.png");
    const QString link = QDir(dir.path()).filePath("link.png");
    QVERIFY(QFile::link(target, link));
    const QString brokenLink = QDir(dir.path()).filePath("broken.png");
    QVERIFY(QFile::link(QDir(dir.path()).filePath("does-not-exist.png"), brokenLink));

    // A symlink to a file is listed; a broken symlink is not.
    QCOMPARE(listImageFiles(dir.path()), absolutePaths(dir.path(), {"link.png", "target.png"}));
}

void TestImageList::sortOrder()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "img2.png");
    makeFile(dir.path(), "img10.png");
    makeFile(dir.path(), "IMG1.png");
    makeFile(dir.path(), "a.png");

    // The directory's default order: case-insensitive, plain string comparison
    // ("img10" before "img2", "IMG1" before "img10").
    QCOMPARE(listImageFiles(dir.path()), absolutePaths(dir.path(), {"a.png", "IMG1.png", "img10.png", "img2.png"}));
}

void TestImageList::returnsAbsolutePathsForRelativeInput()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QDir(dir.path()).mkdir("sub"));
    makeFile(QDir(dir.path()).filePath("sub"), "x.png");
    ScopedCurrentDir cwd(dir.path());
    const QStringList result = listImageFiles("sub");
    QCOMPARE(result, QStringList{QDir(dir.path()).absoluteFilePath("sub/x.png")});
    QVERIFY(QFileInfo(result.first()).isAbsolute());
}

void TestImageList::unicodeAndSpaceNames()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), QString::fromUtf8("naïve café.png"));
    makeFile(dir.path(), "with space.jpg");
    makeFile(dir.path(), QString::fromUtf8("日本語.png"));
    const QStringList result = listImageFiles(dir.path());
    QCOMPARE(result.size(), 3);
    for (const QString &path : result) QVERIFY(QFileInfo(path).isAbsolute());
}

void TestImageList::nonRecursive()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "top.png");
    QVERIFY(QDir(dir.path()).mkdir("sub"));
    makeFile(QDir(dir.path()).filePath("sub"), "nested.png");
    QCOMPARE(listImageFiles(dir.path()), absolutePaths(dir.path(), {"top.png"}));
}

void TestImageList::fiveThousandFilesUnderTwoSeconds()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    for (int i = 0; i < 5000; ++i) makeFile(dir.path(), QString("file%1.png").arg(i, 4, 10, QChar('0')));

    QElapsedTimer timer;
    timer.start();
    const QStringList result = listImageFiles(dir.path());
    const qint64 elapsed = timer.elapsed();

    QCOMPARE(result.size(), 5000);
    QVERIFY2(elapsed < 2000, qPrintable(QString("listImageFiles took %1 ms").arg(elapsed)));
}

void TestImageList::realTestfilesDirectory()
{
    const QString testfiles = qEnvironmentVariable("WAFFLE_TESTFILES_DIR");
    QVERIFY2(!testfiles.isEmpty(), "WAFFLE_TESTFILES_DIR is set by CTest");
    QCOMPARE(listImageFiles(testfiles),
             absolutePaths(testfiles,
                           {"test01.jpg", "test02.jpg", "test03.png", "test06.jpe", "test07.jfif",
                            "test09.gif", "test10.webp", "test11.bmp", "test12.dib", "test14.tiff",
                            "test15.tif", "test16.heic", "test17.heif", "test19.avif", "test20.tga",
                            "test25.jp2", "test26.j2k", "test27.jpx", "test30.pnm"}));
}

void TestImageList::expandLibraryFilesDirsAndMissing()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QDir(dir.path()).mkdir("pics"));
    const QString pics = QDir(dir.path()).filePath("pics");
    makeFile(pics, "a.png");
    makeFile(pics, "b.jpg");
    makeFile(pics, "c.txt");
    const QString single = makeFile(dir.path(), "single.png");
    const QString missing = QDir(dir.path()).filePath("missing.png");

    // Folder expanded (non-recursive, suffix-filtered), file kept as-is,
    // missing path skipped; entry order preserved.
    QCOMPARE(expandPictureLibraryPaths({single, pics, missing}),
             QStringList({single, QDir(pics).absoluteFilePath("a.png"), QDir(pics).absoluteFilePath("b.jpg")}));
}

void TestImageList::expandLibrarySkipsUnsupportedAndKeepsDuplicates()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString text = makeFile(dir.path(), "note.txt");
    const QString image = makeFile(dir.path(), "img.PNG");

    QCOMPARE(expandPictureLibraryPaths({text, image, image}), QStringList({image, image}));
    QCOMPARE(expandPictureLibraryPaths({}), QStringList());
}

// ------------------------------------------------------------ resolveStartupImages

void TestImageList::noArgumentsGivesEmpty()
{
    QVERIFY(resolveStartupImages(QStringList()).isEmpty());
}

void TestImageList::directoryArgumentListsImages()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "a.png");
    makeFile(dir.path(), "b.jpg");
    makeFile(dir.path(), "c.txt");
    QCOMPARE(resolveStartupImages({dir.path()}), absolutePaths(dir.path(), {"a.png", "b.jpg"}));
}

void TestImageList::directoryArgumentWithNoImagesGivesEmpty()
{
    // Q01: an empty result makes the caller enter casual mode.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "notes.txt");
    QVERIFY(resolveStartupImages({dir.path()}).isEmpty());
}

void TestImageList::fileArgumentIsSwappedToFront()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList listing = absolutePaths(dir.path(), {"a.png", "b.png", "c.png", "d.png"});
    for (const QString &path : listing) makeFile(dir.path(), QFileInfo(path).fileName());

    // Opening c gives [c,b,a,d]: a swap, not a rotation.
    const QStringList expected{listing[2], listing[1], listing[0], listing[3]};
    QCOMPARE(resolveStartupImages({listing[2]}), expected);
}

void TestImageList::firstFileLeavesOrderUnchanged()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList listing = absolutePaths(dir.path(), {"a.png", "b.png", "c.png"});
    for (const QString &path : listing) makeFile(dir.path(), QFileInfo(path).fileName());
    QCOMPARE(resolveStartupImages({listing[0]}), listing);
}

void TestImageList::unsupportedFileWarnsAndReturnsFolderListing()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "a.png");
    makeFile(dir.path(), "b.png");
    const QString textFile = makeFile(dir.path(), "note.txt");

    QTest::ignoreMessage(QtWarningMsg,
                         qPrintable(QString("Provided file not found in parent directory listing: %1").arg(textFile)));
    QCOMPARE(resolveStartupImages({textFile}), absolutePaths(dir.path(), {"a.png", "b.png"}));
}

void TestImageList::nonexistentFileInExistingDirWarns()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "a.png");
    const QString missing = QDir(dir.path()).absoluteFilePath("missing.png");

    QTest::ignoreMessage(QtWarningMsg,
                         qPrintable(QString("Provided file not found in parent directory listing: %1").arg(missing)));
    QCOMPARE(resolveStartupImages({missing}), absolutePaths(dir.path(), {"a.png"}));
}

void TestImageList::nonexistentDirectoryGivesEmpty()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // Treated as a file: its parent directory is empty, so the listing is empty.
    const QString missing = QDir(dir.path()).absoluteFilePath("missing");
    QTest::ignoreMessage(QtWarningMsg,
                         qPrintable(QString("Provided file not found in parent directory listing: %1").arg(missing)));
    QVERIFY(resolveStartupImages({missing}).isEmpty());
}

void TestImageList::relativePathAndTrailingSlash()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QDir(dir.path()).mkdir("sub"));
    const QStringList listing = absolutePaths(QDir(dir.path()).filePath("sub"), {"a.png", "b.png"});
    for (const QString &path : listing) makeFile(QDir(dir.path()).filePath("sub"), QFileInfo(path).fileName());

    ScopedCurrentDir cwd(dir.path());
    QCOMPARE(resolveStartupImages({"sub/"}), listing);
    const QStringList expected{listing[1], listing[0]};
    QCOMPARE(resolveStartupImages({"sub/b.png"}), expected);
}

void TestImageList::caseInsensitiveFirstMatchWins()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "A.jpg");
    makeFile(dir.path(), "a.jpg");

    const QStringList listing = listImageFiles(dir.path());
    QCOMPARE(listing.size(), 2);
    // The first case-insensitive match is already element 0, so nothing moves -
    // even though the path we pass may be the *other* spelling.
    QCOMPARE(resolveStartupImages({QDir(dir.path()).filePath("a.jpg")}), listing);
}

void TestImageList::multipleArgumentsAreUsedVerbatim()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeFile(dir.path(), "a.png");

    // No absolute-path conversion, no existence check, no directory expansion,
    // no suffix filter (Q03).
    const QStringList args{"relative.png", dir.path(), "missing.png", "note.txt"};
    QCOMPARE(resolveStartupImages(args), args);
}

WAFFLE_TEST_MAIN(TestImageList)
#include "tst_imagelist.moc"
