#include "casualhistory.h"
#include "imageviewer.h"

#include "support/fixtures.h"
#include "support/test_env.h"
#include "support/viewer_access.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

#ifndef Q_OS_WIN
#include <unistd.h>
#endif

namespace {

// Unique config file inside the temp root, with pictures_library set.
QString casualConfig(const QStringList &directories)
{
    static int counter = 0;
    const QString path = QDir(waffleTestEnvironment().tempPath())
                             .filePath(QString("casual-%1.ini").arg(++counter));
    QSettings settings(path, QSettings::IniFormat);
    settings.setValue("pictures_library", directories.join(QLatin1Char(';')));
    settings.sync();
    return path;
}

// Same again, but through the legacy casualDirectories key.
QString legacyCasualConfig(const QStringList &directories)
{
    static int counter = 0;
    const QString path = QDir(waffleTestEnvironment().tempPath())
                             .filePath(QString("casual-legacy-%1.ini").arg(++counter));
    QSettings settings(path, QSettings::IniFormat);
    settings.setValue("casualDirectories", directories.join(QLatin1Char(';')));
    settings.sync();
    return path;
}

// Default history location: <AppDataLocation>/imager/casual_browsing_mode_images.json
QString historyPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .filePath("imager/casual_browsing_mode_images.json");
}

QJsonObject readHistory()
{
    QFile file(historyPath());
    if (!file.open(QIODevice::ReadOnly)) return QJsonObject();
    return QJsonDocument::fromJson(file.readAll()).object();
}

void writeHistory(const QJsonObject &object)
{
    QDir().mkpath(QFileInfo(historyPath()).absolutePath());
    QFile file(historyPath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) qFatal("could not write history");
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
}

// History keys are stored with native separators.
QString nativeKey(const QString &path) { return QDir::toNativeSeparators(path); }

// Creates `count` distinct PNGs and returns their absolute paths in sorted order.
QStringList makeImages(const QString &dir, int count)
{
    QStringList files;
    for (int i = 0; i < count; ++i)
        files << Fixtures::quadrantPng(dir, QString("img%1.png").arg(i));
    files.sort();
    return files;
}

// Loads casual mode into a fresh viewer.
void startCasual(ImageViewer &viewer)
{
    viewer.startCasualBrowsing();
}

} // namespace

class TestCasual : public QObject
{
    Q_OBJECT

private slots:
    void init();

    // ordering
    void orderingWithoutHistoryIsShuffled();
    void orderingUsesAscendingBins();
    void seededOrderForBrowsing();
    void statsStringFormatAndOrder();
    void noCasualImagesFound();
    void duplicateDirectoriesProduceDuplicates();
    void libraryEntryMayBeAFile();
    void legacyCasualDirectoriesKeyStillWorks();
    void scanIsNonRecursive();
    void historyKeysWithoutFilesAreIgnored();

    // history parsing
    void historyParsing_data();
    void historyParsing();
    void arrayRootIsTreatedAsEmptyObject();
    void emptyFileIsCorrupt();
    void unreadableFile();

    // history path
    void historyPathUsesAppDataLocation();
    void historyPathUsesAppDataEnvWhenSet();
    void historyDirectoryIsCreatedOnDemand();

    // counting
    void countingFirstViewRevisitReload();
    void failedDecodeDoesNotIncrement();
    void nonCasualModeNeverTouchesHistory();
    void otherKeysArePreserved();
    void outputIsIndentedJson();
    void corruptFileIsOverwrittenWithOneEntry();
    void writeFailureFileIsDirectory();
    void writeFailureReadOnlyDirectory();
    void writeFailureCannotCreateDirectory();
};

void TestCasual::init()
{
    const QString parent = QFileInfo(historyPath()).absolutePath();
    if (QFileInfo::exists(parent))
        QFile::setPermissions(parent, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    if (QFileInfo(historyPath()).isDir()) QDir(historyPath()).removeRecursively();
    else QFile::remove(historyPath());
    QFile::remove(parent); // in case a test made "imager" a regular file
    QDir().mkpath(parent);
    QFile::setPermissions(parent, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

// ------------------------------------------------------------------- ordering

void TestCasual::orderingWithoutHistoryIsShuffled()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList files = makeImages(dir.path(), 8);

    QStringList referenceMultiset;
    QSet<QString> firstElements;
    for (int run = 0; run < 30; ++run) {
        QFile::remove(historyPath());
        AppConfig config_viewer(casualConfig({dir.path()}));
        ImageViewer viewer(config_viewer);
        startCasual(viewer);

        QStringList images = ViewerTestAccess::images(viewer);
        QCOMPARE(images.size(), files.size());
        QStringList sorted = images;
        sorted.sort();
        if (referenceMultiset.isEmpty()) referenceMultiset = sorted;
        QCOMPARE(sorted, referenceMultiset); // same multiset every run
        firstElements.insert(images.first());
    }
    // Shuffled within the bin: more than one distinct first element over 30 runs.
    QVERIFY2(firstElements.size() > 1, "the order never changed - the bin is not shuffled");
}

void TestCasual::orderingUsesAscendingBins()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList files = makeImages(dir.path(), 4); // a b c d

    QJsonObject history;
    history[files[0]] = 1;
    history[files[1]] = 0;
    history[files[2]] = 2;
    history[files[3]] = 1;
    writeHistory(history);

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    const QStringList images = ViewerTestAccess::images(viewer);
    QCOMPARE(images.size(), 4);

    // Strictly ascending bins: every 0-count file before every 1-count file, etc.
    QCOMPARE(images[0], files[1]); // count 0
    QCOMPARE(images[3], files[2]); // count 2
    QStringList middle{images[1], images[2]};
    middle.sort();
    QStringList expectedMiddle{files[0], files[3]};
    expectedMiddle.sort();
    QCOMPARE(middle, expectedMiddle);
}

void TestCasual::seededOrderForBrowsing()
{
    const QStringList files{"a", "b", "c", "d"};
    QMap<QString, int> counts;
    counts["a"] = 2;
    counts["b"] = 0;
    counts["c"] = 2;
    counts["d"] = 1;

    std::mt19937 rng(42);
    const BrowsingOrder first = orderForBrowsing(files, counts, rng);
    QCOMPARE(first.stats, QStringLiteral("0x1 1x1 2x2"));
    QCOMPARE(first.files.size(), 4);
    QCOMPARE(first.files[0], QStringLiteral("b")); // ascending bins
    QCOMPARE(first.files[1], QStringLiteral("d"));
    QStringList high{first.files[2], first.files[3]};
    high.sort();
    QCOMPARE(high, QStringList({"a", "c"}));

    // The same seed reproduces the exact output.
    std::mt19937 sameSeed(42);
    QCOMPARE(orderForBrowsing(files, counts, sameSeed).files, first.files);

#ifdef __GLIBCXX__
    // Pin libstdc++'s exact shuffle result; other standard libraries lay out
    // std::shuffle differently.
    QCOMPARE(first.files, QStringList({"b", "d", "c", "a"}));
#endif

    // Files without a history entry are in bin 0.
    std::mt19937 none(7);
    const BrowsingOrder allZero = orderForBrowsing(files, QMap<QString, int>(), none);
    QCOMPARE(allZero.stats, QStringLiteral("0x4"));
    QStringList sorted = allZero.files;
    sorted.sort();
    QCOMPARE(sorted, files);
}

void TestCasual::statsStringFormatAndOrder()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList files = makeImages(dir.path(), 4);

    QJsonObject history;
    history[files[0]] = 2;
    history[files[1]] = 0;
    history[files[2]] = 2;
    history[files[3]] = 1;
    writeHistory(history);

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    // Ascending count order, "<count>x<files>" joined by spaces.
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("0x1 1x1 2x2"));
}

void TestCasual::noCasualImagesFound()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QVERIFY(ViewerTestAccess::images(viewer).isEmpty());
    QCOMPARE(ViewerTestAccess::imageWidget(viewer)->message(), QStringLiteral("No casual images found."));
}

void TestCasual::duplicateDirectoriesProduceDuplicates()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 2);
    AppConfig config_viewer(casualConfig({dir.path(), dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QCOMPARE(ViewerTestAccess::images(viewer).size(), 4);
}

void TestCasual::libraryEntryMayBeAFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList inDir = makeImages(dir.path(), 2);
    QTemporaryDir other;
    QVERIFY(other.isValid());
    const QString single = Fixtures::quadrantPng(other.path(), "single.png");

    // A file pathname is loaded directly; a folder is scanned; a missing
    // pathname contributes nothing.
    AppConfig config_viewer(casualConfig({single, dir.path(), QDir(dir.path()).filePath("missing.png")}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QStringList images = ViewerTestAccess::images(viewer);
    images.sort();
    QStringList expected = inDir;
    expected << single;
    expected.sort();
    QCOMPARE(images, expected);
}

void TestCasual::legacyCasualDirectoriesKeyStillWorks()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 2);

    AppConfig config_viewer(legacyCasualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QCOMPARE(ViewerTestAccess::images(viewer).size(), 2);
}

void TestCasual::scanIsNonRecursive()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);
    QVERIFY(QDir(dir.path()).mkdir("sub"));
    Fixtures::quadrantPng(QDir(dir.path()).filePath("sub"), "nested.png");
    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QCOMPARE(ViewerTestAccess::images(viewer).size(), 1);
}

void TestCasual::historyKeysWithoutFilesAreIgnored()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList files = makeImages(dir.path(), 1);

    QJsonObject history;
    history[QDir(dir.path()).filePath("missing.png")] = 7;
    history[files[0]] = 0;
    writeHistory(history);

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QCOMPARE(ViewerTestAccess::images(viewer), files);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("0x1"));
}

// ------------------------------------------------------------- history parsing

void TestCasual::historyParsing_data()
{
    QTest::addColumn<QByteArray>("valueJson");
    QTest::addColumn<QString>("expectedStats");

    // Corrected against the code: QJsonValue::toInt() only converts values
    // that are exactly representable as int. A string, a fractional double,
    // null, an object or an out-of-range number all yield 0.
    QTest::newRow("string becomes 0") << QByteArray("\"5\"") << QStringLiteral("0x2");
    QTest::newRow("fractional double becomes 0") << QByteArray("2.7") << QStringLiteral("0x2");
    QTest::newRow("integral double is kept") << QByteArray("3.0") << QStringLiteral("0x1 3x1");
    QTest::newRow("integer is kept") << QByteArray("5") << QStringLiteral("0x1 5x1");
    QTest::newRow("null becomes 0") << QByteArray("null") << QStringLiteral("0x2");
    QTest::newRow("nested object becomes 0") << QByteArray("{\"a\": 1}") << QStringLiteral("0x2");
    QTest::newRow("out-of-range double becomes 0") << QByteArray("1e10") << QStringLiteral("0x2");
    QTest::newRow("negative sorts first") << QByteArray("-2") << QStringLiteral("-2x1 0x1");
}

void TestCasual::historyParsing()
{
    QFETCH(QByteArray, valueJson);
    QFETCH(QString, expectedStats);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList files = makeImages(dir.path(), 2);

    const QJsonValue value = QJsonDocument::fromJson("{\"v\":" + valueJson + "}").object().value("v");
    QJsonObject history;
    history[nativeKey(files[0])] = value;
    writeHistory(history);

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), expectedStats);
    QCOMPARE(ViewerTestAccess::images(viewer).size(), 2);
}

void TestCasual::arrayRootIsTreatedAsEmptyObject()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 2);
    QDir().mkpath(QFileInfo(historyPath()).absolutePath());
    QFile file(historyPath());
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write("[1, 2, 3]");
    file.close();

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    // Not a parse error; doc.object() on an array root is an empty object.
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("0x2"));
}

void TestCasual::emptyFileIsCorrupt()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);
    QDir().mkpath(QFileInfo(historyPath()).absolutePath());
    QFile file(historyPath());
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.close();

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    // Startup error, then the per-view error while incrementing; the final
    // message is the one from loadImage.
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Error: Log file corrupted on read."));
    QCOMPARE(readHistory().size(), 1);
}

void TestCasual::unreadableFile()
{
    if (geteuid() == 0) QSKIP("file permissions do not apply to root");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);
    QDir().mkpath(QFileInfo(historyPath()).absolutePath());
    QFile file(historyPath());
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    QVERIFY(QFile::setPermissions(historyPath(), QFileDevice::Permissions()));

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Error: Cannot open log file to save."));
    QVERIFY(QFile::setPermissions(historyPath(), QFileDevice::ReadOwner | QFileDevice::WriteOwner));
}

// ---------------------------------------------------------------- history path

void TestCasual::historyPathUsesAppDataLocation()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QCOMPARE(ViewerTestAccess::casualJsonPath(viewer), historyPath());
    QVERIFY(QFile::exists(historyPath()));
}

void TestCasual::historyPathUsesAppDataEnvWhenSet()
{
    QTemporaryDir appData;
    QVERIFY(appData.isValid());
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);

    ScopedEnv env("APPDATA", appData.path());
    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);

    const QString expected = QDir(appData.path()).filePath("imager/casual_browsing_mode_images.json");
    QCOMPARE(ViewerTestAccess::casualJsonPath(viewer), expected);
    QVERIFY(QFile::exists(expected));
}

void TestCasual::historyDirectoryIsCreatedOnDemand()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);
    QDir(QFileInfo(historyPath()).absolutePath()).removeRecursively();
    QVERIFY(!QFileInfo::exists(QFileInfo(historyPath()).absolutePath()));

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QVERIFY(QFileInfo::exists(historyPath()));
}

// --------------------------------------------------------------------- counting

void TestCasual::countingFirstViewRevisitReload()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 2);

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    const QString first = nativeKey(ViewerTestAccess::images(viewer).first());
    QCOMPARE(readHistory().value(first).toInt(), 1);

    // Revisit: load another image, then come back.
    viewer.nextImage();
    viewer.previousImage();
    QCOMPARE(readHistory().value(first).toInt(), 2);

    // Reload also counts as a view.
    ViewerTestAccess::reload(viewer);
    QCOMPARE(readHistory().value(first).toInt(), 3);

    // The second image was visited once on the way through.
    const QString second = nativeKey(ViewerTestAccess::images(viewer).at(1));
    QCOMPARE(readHistory().value(second).toInt(), 1);
}

void TestCasual::failedDecodeDoesNotIncrement()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);
    const QString broken = Fixtures::textAsImage(dir.path(), QStringLiteral("broken.jpg"));

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QCOMPARE(ViewerTestAccess::images(viewer).size(), 2);

    // The startup order is shuffled, so drop whatever it recorded first.
    QFile::remove(historyPath());

    ViewerTestAccess::loadImage(viewer, broken);
    QVERIFY(!readHistory().contains(nativeKey(broken)));

    // The good file still increments normally.
    const QString good = Fixtures::quadrantPng(dir.path(), "img0.png");
    ViewerTestAccess::loadImage(viewer, good);
    QCOMPARE(readHistory().value(nativeKey(good)).toInt(), 1);
}

void TestCasual::nonCasualModeNeverTouchesHistory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString image = Fixtures::quadrantPng(dir.path());
    QFile::remove(historyPath());

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    viewer.showImages(QStringList{image});
    QVERIFY(!QFile::exists(historyPath()));
}

void TestCasual::otherKeysArePreserved()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList files = makeImages(dir.path(), 1);

    QJsonObject history;
    history[QStringLiteral("some/other/key.png")] = 3;
    history[files[0]] = 5;
    writeHistory(history);

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    const QJsonObject after = readHistory();
    QCOMPARE(after.value(QStringLiteral("some/other/key.png")).toInt(), 3);
    QCOMPARE(after.value(files[0]).toInt(), 6);
}

void TestCasual::outputIsIndentedJson()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QFile file(historyPath());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString content = QString::fromUtf8(file.readAll());
    QVERIFY2(content.contains(QLatin1Char('\n')), qPrintable(content));
    QVERIFY2(content.contains(QLatin1String("\n    ")), qPrintable(content));
}

void TestCasual::corruptFileIsOverwrittenWithOneEntry()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);
    QDir().mkpath(QFileInfo(historyPath()).absolutePath());
    {
        QFile file(historyPath());
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("this is not json");
    }

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    // Q11: history is lost - the corrupt file is replaced by the current entry.
    const QJsonObject after = readHistory();
    QCOMPARE(after.size(), 1);
    QCOMPARE(after.begin().value().toInt(), 1);
}

void TestCasual::writeFailureFileIsDirectory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);
    QDir().mkpath(historyPath()); // the "file" is a directory

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Error: Cannot open log file to save."));
    QDir(historyPath()).removeRecursively();
}

void TestCasual::writeFailureReadOnlyDirectory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);
    const QString parent = QFileInfo(historyPath()).absolutePath();
    QDir().mkpath(parent);
    QVERIFY(QFile::setPermissions(parent, QFileDevice::ReadOwner | QFileDevice::ExeOwner));

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QVERIFY(QFile::setPermissions(parent,
                                  QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Error: Cannot open log file to save."));
}

void TestCasual::writeFailureCannotCreateDirectory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeImages(dir.path(), 1);
    const QString parent = QFileInfo(historyPath()).absolutePath();
    QDir(parent).removeRecursively();
    {
        QFile blocker(parent); // "imager" exists as a regular file
        QVERIFY(blocker.open(QIODevice::WriteOnly));
    }

    AppConfig config_viewer(casualConfig({dir.path()}));
    ImageViewer viewer(config_viewer);
    startCasual(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Error: Failed to create log directory."));
    QFile::remove(parent);
}

WAFFLE_TEST_MAIN(TestCasual)
#include "tst_casual.moc"
