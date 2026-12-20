#include "imageviewer.h"

#include "support/fake_tool.h"
#include "support/fixtures.h"
#include "support/test_env.h"
#include "support/viewer_access.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>

#ifndef Q_OS_WIN
#include <unistd.h>
#endif

namespace {

// Unique config file in the temp root.
QString makeConfig(const QList<QPair<QString, QString>> &values = {})
{
    static int counter = 0;
    const QString path = QDir(waffleTestEnvironment().tempPath()).filePath(QString("loading-%1.ini").arg(++counter));
    QSettings settings(path, QSettings::IniFormat);
    for (const auto &pair : values) settings.setValue(pair.first, pair.second);
    settings.sync();
    return path;
}

// Copies `source` to `dir/name` and returns the new path.
QString copyAs(const QString &source, const QString &dir, const QString &name)
{
    const QString destination = QDir(dir).filePath(name);
    QFile::remove(destination);
    if (!QFile::copy(source, destination)) qFatal("could not copy fixture");
    return destination;
}

// MD5 of a file, computed independently of production.
QString md5Of(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) qFatal("could not read file for md5");
    return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Md5).toHex();
}

QString proxyCachePath(const QString &sourceFile)
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(md5Of(sourceFile) + ".png");
}

// The pixmap currently shown by the image label.
// Load errors are shown in the image label (where the picture would be), not
// in the status label.
QString imageMessage(const ImageViewer &viewer)
{
    return ViewerTestAccess::imageWidget(viewer)->message();
}

QImage labelImage(const ImageViewer &viewer)
{
    // grab() renders in the widget's own format; normalize for comparisons.
    return ViewerTestAccess::imageWidget(viewer)->grab().toImage().convertToFormat(QImage::Format_ARGB32);
}

QString windowTitleOf(const ImageViewer &viewer)
{
    return viewer.windowTitle();
}

} // namespace

class TestLoading : public QObject
{
    Q_OBJECT

private slots:
    void cleanup();

    // native loading
    void nativePngLoad();
    void nativeJpegLoad();
    void infoLabelFormat();

    // failure matrix
    void failureMatrix_data();
    void failureMatrix();

    // Q09 stale state after failures
    void proxyFailureKeepsPreviousState();
    void decodeFailureKeepsLeftLabel();

    // alpha
    void alphaCompositedOnCheckerboard();
    void alphaInFitAndCustom();

    // reload
    void reloadAfterSizeChange();
    void reloadSameSizeNewPixels();

    // Viewport-only rendering
    void largeZoomDoesNotMaterializeScaledImage();

    // proxy
    void proxyCallsMagickOnceThenCacheHit();
    void proxyIdenticalBytesShareCacheFile();
    void proxyExtension_matrix_data();
    void proxyExtension_matrix();
    void proxyUsesConfiguredMagickPath();
    void proxyEmptyMagickPathUsesPath();
    void proxyConversionFailure();
    void proxyNoOutputFailsToLoad();
    void proxyGarbagePoisonsCache();
    void proxyUnreadableSource();

    // integration smoke over testfiles/
    void realFiles_data();
    void realFiles();
};

void TestLoading::cleanup()
{
    // Remove proxy cache files left directly in TMPDIR (inside the temp root).
    QDir cache(QStandardPaths::writableLocation(QStandardPaths::TempLocation));
    for (const QString &name : cache.entryList({"*.png"}, QDir::Files)) cache.remove(name);
}

// --------------------------------------------------------------- native loading

void TestLoading::nativePngLoad()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString png = Fixtures::quadrantPng(dir.path());
    const QString other = Fixtures::solidPng(dir.path(), 4, 4);

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({png, other});

    QCOMPARE(windowTitleOf(viewer), QStringLiteral("quad.png - Waffle"));
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Fit);
    QCOMPARE(ViewerTestAccess::originalPixmap(viewer).size(), QSize(8, 8));
}

void TestLoading::nativeJpegLoad()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString jpeg = Fixtures::solidJpeg(dir.path(), 16, 9);

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({jpeg});

    QCOMPARE(windowTitleOf(viewer), QStringLiteral("solid.jpg - Waffle"));
    QCOMPARE(ViewerTestAccess::originalPixmap(viewer).size(), QSize(16, 9));
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Fit);
}

void TestLoading::infoLabelFormat()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString png = Fixtures::quadrantPng(dir.path());
    const QString other = Fixtures::solidPng(dir.path(), 4, 4);

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({png, other});
    viewer.resize(1043, 600);
    viewer.show();
    QCoreApplication::processEvents();
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::Fit);

    // "i/N   z.zzzx   W x H": three spaces between fields, three decimals.
    const QString text = ViewerTestAccess::leftText(viewer);
    QVERIFY2(QRegularExpression(QStringLiteral("^1/2   \\d+\\.\\d{3}x   8 x 8$")).match(text).hasMatch(),
             qPrintable(text));

    // 1:1 gives the exact zoom value.
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);
    QCOMPARE(ViewerTestAccess::leftText(viewer), QStringLiteral("1/2   1.000x   8 x 8"));
}

// ---------------------------------------------------------------- failure matrix

void TestLoading::failureMatrix_data()
{
    QTest::addColumn<QString>("kind");
    QTest::newRow("nonexistent") << "nonexistent";
    QTest::newRow("zero-byte png") << "zero-byte";
    QTest::newRow("text as jpg") << "text";
    QTest::newRow("truncated jpeg") << "truncated";
    QTest::newRow("directory path") << "directory";
}

void TestLoading::failureMatrix()
{
    QFETCH(QString, kind);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QString path;
    if (kind == "nonexistent") path = QDir(dir.path()).filePath("missing.png");
    else if (kind == "zero-byte") path = Fixtures::emptyFile(dir.path());
    else if (kind == "text") path = Fixtures::textAsImage(dir.path());
    else if (kind == "truncated") path = Fixtures::truncatedJpeg(dir.path());
    else path = dir.path();

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({path});

    QCOMPARE(imageMessage(viewer),
             QStringLiteral("Failed to load image: ") + QFileInfo(path).fileName());
    QVERIFY(ViewerTestAccess::originalPixmap(viewer).isNull());
    QVERIFY(ViewerTestAccess::leftText(viewer).isEmpty());
}

// ------------------------------------------------------------ Q09 stale state

void TestLoading::proxyFailureKeepsPreviousState()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool magick(bin.path(), "magick");
    magick.exitCode(1);
    TestPath path(bin.path());

    const QString good = Fixtures::quadrantPng(dir.path());
    const QString heic = copyAs(good, dir.path(), "broken.heic");

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({good});
    const QString oldTitle = windowTitleOf(viewer);
    const QSize oldSize = ViewerTestAccess::originalPixmap(viewer).size();
    const QString oldLeft = ViewerTestAccess::leftText(viewer);

    ViewerTestAccess::loadImage(viewer, heic);

    // Q09: the proxy failure returns early - pixmap, title and left label
    // still describe the previous image.
    QCOMPARE(windowTitleOf(viewer), oldTitle);
    QCOMPARE(ViewerTestAccess::originalPixmap(viewer).size(), oldSize);
    QCOMPARE(ViewerTestAccess::leftText(viewer), oldLeft);
    QCOMPARE(imageMessage(viewer),
             QStringLiteral("Failed to convert broken.heic (check that ImageMagick is installed, or set magickPath in config.ini)"));
}

void TestLoading::decodeFailureKeepsLeftLabel()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString good = Fixtures::quadrantPng(dir.path());
    const QString bad = Fixtures::textAsImage(dir.path());

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({good});
    const QString oldLeft = ViewerTestAccess::leftText(viewer);
    QVERIFY(!oldLeft.isEmpty());

    ViewerTestAccess::loadImage(viewer, bad);

    // QPixmap::load nulls the pixmap but the left info label stays stale.
    QVERIFY(ViewerTestAccess::originalPixmap(viewer).isNull());
    QCOMPARE(ViewerTestAccess::leftText(viewer), oldLeft);
    QCOMPARE(imageMessage(viewer), QStringLiteral("Failed to load image: text.jpg"));
}

// ------------------------------------------------------------------------ alpha

void TestLoading::alphaCompositedOnCheckerboard()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString alpha = Fixtures::alphaPng(dir.path());

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({alpha});
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    // The checkerboard is built once, at the image's own size, 1px squares.
    const QImage checker = ViewerTestAccess::imageWidget(viewer)->checkerboard().toImage();
    QCOMPARE(checker.size(), QSize(4, 4));
    QCOMPARE(checker.pixelColor(0, 0), QColor(QStringLiteral("#DBFFFF")));
    QCOMPARE(checker.pixelColor(1, 0), QColor(QStringLiteral("#FFE2F3")));
    QCOMPARE(checker.pixelColor(0, 1), QColor(QStringLiteral("#FFE2F3")));
    QCOMPARE(checker.pixelColor(1, 1), QColor(QStringLiteral("#DBFFFF")));

    const QImage shown = labelImage(viewer);
    QVERIFY(!shown.isNull());
    QCOMPARE(shown.pixelColor(0, 0), QColor(QStringLiteral("#DBFFFF"))); // transparent -> cyan
    QCOMPARE(shown.pixelColor(0, 1), QColor(QStringLiteral("#FFE2F3"))); // transparent -> pink
    const QColor half = shown.pixelColor(1, 0); // half-transparent red over pink #FFE2F3
    QCOMPARE(half.red(), 255);
    QVERIFY2(qAbs(half.green() - 113) <= 2, qPrintable(QString::number(half.green())));
    QVERIFY2(qAbs(half.blue() - 121) <= 2, qPrintable(QString::number(half.blue())));
    QCOMPARE(shown.pixelColor(2, 0), QColor(0, 0, 255)); // opaque pixel unchanged
}

void TestLoading::alphaInFitAndCustom()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString alpha = Fixtures::alphaPng(dir.path());
    const QString jpeg = Fixtures::solidJpeg(dir.path(), 4, 4);

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({alpha});
    viewer.resize(400, 300);
    viewer.show();
    QCoreApplication::processEvents();

    for (const auto state : {ZoomModel::State::Fit, ZoomModel::State::Custom}) {
        if (state == ZoomModel::State::Custom)
            ViewerTestAccess::zoomOffset(viewer, 1, QPoint(10, 10));
        else
            ViewerTestAccess::setZoomState(viewer, state);
        const QImage shown = labelImage(viewer);
        QVERIFY(!shown.isNull());
        // Compositing makes the result fully opaque.
        for (int y = 0; y < shown.height(); y += qMax(1, shown.height() / 8))
            for (int x = 0; x < shown.width(); x += qMax(1, shown.width() / 8))
                QCOMPARE(shown.pixelColor(x, y).alpha(), 255);
    }

    // An opaque JPEG is shown unchanged (no checkerboard needed).
    viewer.showImages({jpeg});
    QVERIFY(ViewerTestAccess::imageWidget(viewer)->checkerboard().isNull());
    QCOMPARE(labelImage(viewer).pixelColor(0, 0).alpha(), 255);
}

// ----------------------------------------------------------------------- reload

void TestLoading::reloadAfterSizeChange()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});
    QVERIFY(ViewerTestAccess::leftText(viewer).contains("8 x 8"));

    Fixtures::solidPng(dir.path(), 16, 16, Qt::red, QStringLiteral("quad.png"));
    ViewerTestAccess::reload(viewer);
    QVERIFY2(ViewerTestAccess::leftText(viewer).contains("16 x 16"), qPrintable(ViewerTestAccess::leftText(viewer)));
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Reloaded!"));
}

void TestLoading::reloadSameSizeNewPixels()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = Fixtures::solidPng(dir.path(), 8, 8, Qt::red, QStringLiteral("same.png"));
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});
    QCOMPARE(ViewerTestAccess::originalPixmap(viewer).toImage().pixelColor(0, 0), QColor(Qt::red));

    // Same size, different pixels, bumped mtime: must not come from a stale cache.
    QThread::msleep(20);
    Fixtures::solidPng(dir.path(), 8, 8, Qt::blue, QStringLiteral("same.png"));
    {
        QFile touched(file);
        QVERIFY(touched.open(QIODevice::ReadWrite));
        QVERIFY(touched.setFileTime(QDateTime::currentDateTime().addSecs(10),
                                   QFileDevice::FileModificationTime));
    }

    ViewerTestAccess::reload(viewer);
    QCOMPARE(ViewerTestAccess::originalPixmap(viewer).toImage().pixelColor(0, 0), QColor(Qt::blue));
}

void TestLoading::largeZoomDoesNotMaterializeScaledImage()
{
    // A 4x4 image at ~32000px displayed size paints one small region without
    // ever allocating the 32000x32000 scaled pixmap.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString tiny = Fixtures::solidPng(dir.path(), 4, 4);

    ImageWidget widget;
    QPixmap source(tiny);
    QVERIFY(!source.isNull());
    widget.setImage(source);
    widget.setDisplayedSize(QSize(32000, 32000));
    QCoreApplication::processEvents();

    auto rssKb = []() -> long {
#if defined(Q_OS_LINUX)
        QFile statm(QStringLiteral("/proc/self/statm"));
        if (!statm.open(QIODevice::ReadOnly)) return -1;
        const QList<QByteArray> fields = statm.readAll().split(' ');
        if (fields.size() < 2) return -1;
        const long pageKb = ::sysconf(_SC_PAGESIZE) / 1024;
        return fields[1].trimmed().toLong() * pageKb; // resident pages
#else
        return -1;
#endif
    };

    const long before = rssKb();
    widget.grab(QRect(0, 0, 100, 100)); // force painting of a small region
    const long after = rssKb();

    if (before >= 0 && after >= 0) {
        const long growthKb = after - before;
        QVERIFY2(growthKb < 20 * 1024,
                 qPrintable(QString("RSS grew %1 KB").arg(growthKb)));
    }

    // Region mapping: a 100x100 target maps back to a small source rectangle,
    // not the whole image.
    const QRect sourceRegion = ImageWidget::sourceRectForTarget(QRect(1000, 1000, 100, 100),
                                                                QSize(32000, 32000), QSize(4, 4), 2);
    QVERIFY(sourceRegion.left() >= 0);
    QVERIFY(sourceRegion.width() < 4); // already covers the whole 4px image
    // A half-size target maps back to half the source.
    const QRect halfTarget = ImageWidget::sourceRectForTarget(QRect(0, 0, 16000, 16000),
                                                              QSize(32000, 32000), QSize(4, 4), 0);
    QCOMPARE(halfTarget.width(), 2);
    QCOMPARE(halfTarget.height(), 2);
}

// ------------------------------------------------------------------------ proxy

void TestLoading::proxyCallsMagickOnceThenCacheHit()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    const QString png = Fixtures::quadrantPng(dir.path());
    FakeTool magick(bin.path(), "magick");
    magick.copyToArg(png, 2);
    TestPath path(bin.path());

    const QString heic = copyAs(png, dir.path(), "photo.heic");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);

    ViewerTestAccess::loadImage(viewer, heic);
    QCOMPARE(magick.callCount(), 1);
    QCOMPARE(magick.calls().first(), QStringList({heic, proxyCachePath(heic)}));
    QVERIFY(QFile::exists(proxyCachePath(heic)));

    // Second load is a cache hit: no second magick call.
    ViewerTestAccess::loadImage(viewer, heic);
    QCOMPARE(magick.callCount(), 1);
}

void TestLoading::proxyIdenticalBytesShareCacheFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    const QString png = Fixtures::quadrantPng(dir.path());
    FakeTool magick(bin.path(), "magick");
    magick.copyToArg(png, 2);
    TestPath path(bin.path());

    const QString first = copyAs(png, dir.path(), "first.heic");
    const QString second = copyAs(png, dir.path(), "second.heic");
    QCOMPARE(md5Of(first), md5Of(second));

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    ViewerTestAccess::loadImage(viewer, first);
    ViewerTestAccess::loadImage(viewer, second);
    QCOMPARE(magick.callCount(), 1); // identical bytes -> one cache file
}

void TestLoading::proxyExtension_matrix_data()
{
    QTest::addColumn<QString>("suffix");
    QTest::addColumn<bool>("proxy");

    QTest::newRow("heic") << "heic" << true;
    QTest::newRow("heif") << "heif" << true;
    QTest::newRow("avif") << "avif" << true;
    QTest::newRow("jp2") << "jp2" << true;
    QTest::newRow("j2k") << "j2k" << true;
    QTest::newRow("jpx") << "jpx" << true;
    QTest::newRow("png") << "png" << false;
    QTest::newRow("jpg") << "jpg" << false;
    QTest::newRow("gif") << "gif" << false;
    QTest::newRow("tiff") << "tiff" << false;
}

void TestLoading::proxyExtension_matrix()
{
    QFETCH(QString, suffix);
    QFETCH(bool, proxy);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    const QString png = Fixtures::quadrantPng(dir.path());
    FakeTool magick(bin.path(), "magick");
    magick.copyToArg(png, 2);
    TestPath path(bin.path());

    const QString file = copyAs(png, dir.path(), "image." + suffix);
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    ViewerTestAccess::loadImage(viewer, file);

    QCOMPARE(magick.callCount(), proxy ? 1 : 0);
    // Whether proxied or native, the image must end up loaded.
    QCOMPARE(ViewerTestAccess::originalPixmap(viewer).size(), QSize(8, 8));
}

void TestLoading::proxyUsesConfiguredMagickPath()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir configuredBin;
    QTemporaryDir pathBin;
    QVERIFY(configuredBin.isValid());
    QVERIFY(pathBin.isValid());
    const QString png = Fixtures::quadrantPng(dir.path());
    FakeTool configured(configuredBin.path(), "magick");
    configured.copyToArg(png, 2);
    FakeTool fromPath(pathBin.path(), "magick");
    TestPath path(pathBin.path());

    const QString heic = copyAs(png, dir.path(), "photo.heic");
    AppConfig config_viewer(makeConfig({{"magickPath", configured.path()}}));
    ImageViewer viewer(config_viewer);
    ViewerTestAccess::loadImage(viewer, heic);

    QCOMPARE(configured.callCount(), 1);
    QCOMPARE(fromPath.callCount(), 0);
}

void TestLoading::proxyEmptyMagickPathUsesPath()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    const QString png = Fixtures::quadrantPng(dir.path());
    FakeTool magick(bin.path(), "magick");
    magick.copyToArg(png, 2);
    TestPath path(bin.path());

    const QString heic = copyAs(png, dir.path(), "photo.heic");
    AppConfig config_viewer(makeConfig({{"magickPath", ""}}));
    ImageViewer viewer(config_viewer);
    ViewerTestAccess::loadImage(viewer, heic);
    QCOMPARE(magick.callCount(), 1);
}

void TestLoading::proxyConversionFailure()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool magick(bin.path(), "magick");
    magick.exitCode(2);
    TestPath path(bin.path());

    const QString heic = copyAs(Fixtures::quadrantPng(dir.path()), dir.path(), "bad.heic");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    ViewerTestAccess::loadImage(viewer, heic);
    QCOMPARE(imageMessage(viewer),
             QStringLiteral("Failed to convert bad.heic (check that ImageMagick is installed, or set magickPath in config.ini)"));
}

void TestLoading::proxyNoOutputFailsToLoad()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool magick(bin.path(), "magick"); // exit 0, writes nothing
    TestPath path(bin.path());

    const QString heic = copyAs(Fixtures::quadrantPng(dir.path()), dir.path(), "empty.heic");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    ViewerTestAccess::loadImage(viewer, heic);
    QCOMPARE(imageMessage(viewer), QStringLiteral("Failed to load image: empty.heic"));
}

void TestLoading::proxyGarbagePoisonsCache()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool magick(bin.path(), "magick");
    magick.garbageToArg(2);
    TestPath path(bin.path());

    const QString heic = copyAs(Fixtures::quadrantPng(dir.path()), dir.path(), "garbage.heic");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);

    ViewerTestAccess::loadImage(viewer, heic);
    QCOMPARE(imageMessage(viewer), QStringLiteral("Failed to load image: garbage.heic"));
    QCOMPARE(magick.callCount(), 1);

    // Q10: the poisoned cache file is trusted forever - magick is not re-run.
    ViewerTestAccess::loadImage(viewer, heic);
    QCOMPARE(magick.callCount(), 1);
}

void TestLoading::proxyUnreadableSource()
{
    if (geteuid() == 0) QSKIP("file permissions do not apply to root");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString heic = copyAs(Fixtures::quadrantPng(dir.path()), dir.path(), "secret.heic");
    QVERIFY(QFile::setPermissions(heic, QFileDevice::Permissions()));

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    ViewerTestAccess::loadImage(viewer, heic);
    QFile::setPermissions(heic, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    QCOMPARE(imageMessage(viewer), QStringLiteral("Failed to open file: secret.heic"));
}

// ------------------------------------------------- integration over testfiles/

void TestLoading::realFiles_data()
{
    QTest::addColumn<QString>("path");

    const QString testfiles = qEnvironmentVariable("WAFFLE_TESTFILES_DIR");
    if (testfiles.isEmpty()) qFatal("WAFFLE_TESTFILES_DIR is set by CTest");
    const QStringList files = QDir(testfiles).entryList(QDir::Files, QDir::Name);
    QCOMPARE(files.size(), 19);
    for (const QString &name : files) QTest::newRow(qPrintable(name)) << QDir(testfiles).filePath(name);
}

void TestLoading::realFiles()
{
    QFETCH(QString, path);
    const QString suffix = QFileInfo(path).suffix().toLower();
    const QStringList proxySuffixes{"heic", "heif", "avif", "jp2", "j2k", "jpx"};
    const bool needsProxy = proxySuffixes.contains(suffix);

    if (needsProxy) {
        // Real ImageMagick only; labeled integration.
        if (QStandardPaths::findExecutable("magick").isEmpty()
            && QStandardPaths::findExecutable("convert").isEmpty())
            QSKIP("no ImageMagick on this machine");
        AppConfig config_viewer(makeConfig());
        ImageViewer viewer(config_viewer);
        viewer.showImages({path});
        QVERIFY2(!ViewerTestAccess::originalPixmap(viewer).isNull(),
                 qPrintable(ViewerTestAccess::statusText(viewer)));
        return;
    }

    if (!QImageReader::supportedImageFormats().contains(suffix.toUtf8()))
        QSKIP("this QImageReader build does not list the format");

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({path});
    QVERIFY2(!ViewerTestAccess::originalPixmap(viewer).isNull(),
             qPrintable(ViewerTestAccess::statusText(viewer)));
}

WAFFLE_TEST_MAIN(TestLoading)
#include "tst_loading.moc"
