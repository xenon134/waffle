// One test per quirk in the plan's catalog, named quirk_Qnn_<what> so that
// flipping a quirk later is a one-place edit. These pin *current* behavior,
// odd as it may be - see tests/README.md for the corrections found while
// writing them.

#include "imageviewer.h"
#include "imageformats.h"
#include "platform.h"
#include "startup.h"

#include "support/fake_tool.h"
#include "support/fixtures.h"
#include "support/test_env.h"
#include "support/ui_driver.h"
#include "support/viewer_access.h"

#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QScrollBar>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace {

QString makeConfig(const QList<QPair<QString, QString>> &values = {})
{
    static int counter = 0;
    const QString path = QDir(waffleTestEnvironment().tempPath()).filePath(QString("quirk-%1.ini").arg(++counter));
    QSettings settings(path, QSettings::IniFormat);
    for (const auto &pair : values) settings.setValue(pair.first, pair.second);
    settings.sync();
    return path;
}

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

QString proxyCachePath(const QString &sourceFile)
{
    QFile file(sourceFile);
    if (!file.open(QIODevice::ReadOnly)) qFatal("cannot read proxy source");
    const QByteArray md5 = QCryptographicHash::hash(file.readAll(), QCryptographicHash::Md5).toHex();
    return QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(md5 + ".png");
}

} // namespace

class TestQuirks : public QObject
{
    Q_OBJECT

private slots:
    void cleanup();
    void quirk_Q01_emptyListMeansCasualMode();
    void quirk_Q02_singleFileSwappedToFront();
    void quirk_Q03_multipleArgumentsVerbatim();
    void quirk_Q04_plusZoomsOutMinusZoomsInTopLeftAnchor();
    void quirk_Q05_wheelStepSignOnlyAndMaxZoom();
    void quirk_Q06_smallImageAnchorApproximate();
    void quirk_Q07_fitUpscalesAndZoomIsDisplayedWidth();
    void quirk_Q08_deleteKeepsEntry();
    void quirk_Q09_failedLoadKeepsPreviousState();
    void quirk_Q10_proxyCacheTrustsAnyExistingFile();
    void quirk_Q11_historyRewriteIncrementsAndLosesCorruptData();
    void quirk_Q12_casualOrderingPathAndDuplicates();
    void quirk_Q13_downloadNamingAndOverwrite();
    void quirk_Q14_copyUsesOriginalFileNotProxy();
    void quirk_Q15_statusIsNeverClearedByNavigation();
    void quirk_Q16_commaValueAndDeleteCommandNotSplit();
    void quirk_Q17_geometryPersistence();
    void quirk_Q18_dbusSendExitsZeroWithoutService();
    void quirk_Q19_f11UnboundAndNoReloadButton();
    void quirk_Q20_supportedSuffixMayNotDecode();
    void quirk_Q21_windowsArgvEncoding();
};

void TestQuirks::cleanup()
{
    QDir cache(QStandardPaths::writableLocation(QStandardPaths::TempLocation));
    for (const QString &name : cache.entryList({"*.png"}, QDir::Files)) cache.remove(name);
}

void TestQuirks::quirk_Q01_emptyListMeansCasualMode()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Fixtures::quadrantPng(dir.path());

    AppConfig config_viewer(makeConfig({{"casualDirectories", dir.path()}}));
    ImageViewer viewer(config_viewer);
    viewer.startCasualBrowsing(); // "no images" == casual browsing

    QVERIFY(ViewerTestAccess::isCasualMode(viewer));
    QCOMPARE(ViewerTestAccess::images(viewer).size(), 1); // scanned casualDirectories
    QVERIFY(!ViewerTestAccess::casualJsonPath(viewer).isEmpty());
}

void TestQuirks::quirk_Q02_singleFileSwappedToFront()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QStringList listing;
    for (const char *name : {"a.png", "b.png", "c.png", "d.png"})
        listing << Fixtures::quadrantPng(dir.path(), QLatin1String(name));

    // A swap, not a rotation: opening c gives [c,b,a,d].
    const QStringList expected{listing[2], listing[1], listing[0], listing[3]};
    QCOMPARE(resolveStartupImages({listing[2]}), expected);
}

void TestQuirks::quirk_Q03_multipleArgumentsVerbatim()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // No absolute-path conversion, existence check, directory expansion or filter.
    const QStringList args{"relative.png", dir.path(), "missing.png", "note.txt"};
    QCOMPARE(resolveStartupImages(args), args);
}

void TestQuirks::quirk_Q04_plusZoomsOutMinusZoomsInTopLeftAnchor()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.resize(800, 600);
    viewer.show();
    viewer.showImages({Fixtures::solidPng(dir.path(), 1000, 800)});
    QCoreApplication::processEvents();
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    QScrollBar *hBar = ViewerTestAccess::scrollArea(viewer)->horizontalScrollBar();
    hBar->setValue(50);

    QTest::keyClick(&viewer, Qt::Key_Minus); // zooms IN
    const double zoomedIn = ViewerTestAccess::zoomLevel(viewer);
    QVERIFY(zoomedIn > 1.0);
    // Anchor is the viewport top-left (QPoint()), so the image point at 0,0 stays.
    QVERIFY(qAbs(hBar->value() / zoomedIn - 50.0) <= 1.0);

    QTest::keyClick(&viewer, Qt::Key_Plus); // zooms OUT
    QVERIFY(ViewerTestAccess::zoomLevel(viewer) < zoomedIn);
}

void TestQuirks::quirk_Q05_wheelStepSignOnlyAndMaxZoom()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.resize(800, 600);
    viewer.show();
    viewer.showImages({Fixtures::solidPng(dir.path(), 4, 4)});
    QCoreApplication::processEvents();
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);
    QWidget *viewport = ViewerTestAccess::scrollArea(viewer)->viewport();

    UiDriver::sendWheel(viewport, QPoint(2, 2), 120);
    const double first = ViewerTestAccess::zoomLevel(viewer);
    QVERIFY(qAbs(first - 1.08383) < 1e-9);
    // A tiny delta has the same effect: only the sign counts.
    UiDriver::sendWheel(viewport, QPoint(2, 2), 1);
    QVERIFY(qAbs(ViewerTestAccess::zoomLevel(viewer) / first - 1.08383) < 1e-9);
    // Horizontal-only wheel is ignored.
    const double before = ViewerTestAccess::zoomLevel(viewer);
    QWheelEvent horizontal(QPointF(2, 2), QPointF(2, 2), QPoint(), QPoint(120, 0), Qt::NoButton,
                           Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(viewport, &horizontal);
    QCOMPARE(ViewerTestAccess::zoomLevel(viewer), before);
    // Maximum clamp: min(viewport width, height) / 1px.
    for (int i = 0; i < 100; ++i) UiDriver::sendWheel(viewport, QPoint(2, 2), 120);
    QCOMPARE(ViewerTestAccess::zoomLevel(viewer), ZoomModel::maxLevel(viewport->size()));
}

void TestQuirks::quirk_Q06_smallImageAnchorApproximate()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.resize(800, 600);
    viewer.show();
    viewer.showImages({Fixtures::quadrantPng(dir.path())});
    QCoreApplication::processEvents();
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    QScrollBar *hBar = ViewerTestAccess::scrollArea(viewer)->horizontalScrollBar();
    QScrollBar *vBar = ViewerTestAccess::scrollArea(viewer)->verticalScrollBar();
    QCOMPARE(hBar->maximum(), 0); // image smaller than viewport: no centering offset in the math
    QCOMPARE(vBar->maximum(), 0);
    UiDriver::sendWheel(ViewerTestAccess::scrollArea(viewer)->viewport(), QPoint(400, 300), 120);
    QCOMPARE(hBar->value(), 0);
    QCOMPARE(vBar->value(), 0);
}

void TestQuirks::quirk_Q07_fitUpscalesAndZoomIsDisplayedWidth()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.resize(800, 600);
    viewer.show();
    viewer.showImages({Fixtures::quadrantPng(dir.path())});
    QCoreApplication::processEvents();

    const int displayedWidth = ViewerTestAccess::imageWidget(viewer)->grab().width();
    QVERIFY(displayedWidth > 8); // Fit upscales a tiny image
    // Effective zoom > 4 here, so the Fast transform is used.
    QCOMPARE(ViewerTestAccess::imageWidget(viewer)->grab().toImage().convertToFormat(QImage::Format_ARGB32),
             ViewerTestAccess::originalPixmap(viewer)
                 .scaled(ViewerTestAccess::scrollArea(viewer)->viewport()->size(), Qt::KeepAspectRatio,
                         Qt::FastTransformation)
                 .toImage().convertToFormat(QImage::Format_ARGB32));
    // The zoom in the label is displayed width / original width, not the ideal ratio.
    QVERIFY2(ViewerTestAccess::leftText(viewer).contains(
                 QString::number(displayedWidth / 8.0, 'f', 3) + "x"),
             qPrintable(ViewerTestAccess::leftText(viewer)));
}

void TestQuirks::quirk_Q08_deleteKeepsEntry()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool gio(bin.path(), "gio");
    const QStringList files{Fixtures::quadrantPng(dir.path(), "a.png"), Fixtures::quadrantPng(dir.path(), "b.png")};
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages(files);
    viewer.show();
    QCoreApplication::processEvents();

    TestPath path(bin.path());
    ViewerTestAccess::deleteImage(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Deleted!"));
    QCOMPARE(ViewerTestAccess::images(viewer), files); // entry stays
    QVERIFY(!ViewerTestAccess::originalPixmap(viewer).isNull()); // pixmap stays

    // What the real delete backend would have done:
    QVERIFY(QFile::remove(files[0]));
    viewer.nextImage();
    viewer.previousImage(); // back to the deleted one
    QCOMPARE(ViewerTestAccess::imageWidget(viewer)->message(), QStringLiteral("Failed to load image: a.png"));
}

void TestQuirks::quirk_Q09_failedLoadKeepsPreviousState()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool magick(bin.path(), "magick");
    magick.exitCode(1);
    TestPath path(bin.path());

    const QString good = Fixtures::quadrantPng(dir.path());
    const QString broken = QDir(dir.path()).filePath("broken.heic");
    QVERIFY(QFile::copy(good, broken));

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({good});
    const QString oldTitle = viewer.windowTitle();
    const QSize oldSize = ViewerTestAccess::originalPixmap(viewer).size();
    const QString oldLeft = ViewerTestAccess::leftText(viewer);

    ViewerTestAccess::loadImage(viewer, broken);
    // Early return: pixmap, title and left label still describe the old image.
    QCOMPARE(viewer.windowTitle(), oldTitle);
    QCOMPARE(ViewerTestAccess::originalPixmap(viewer).size(), oldSize);
    QCOMPARE(ViewerTestAccess::leftText(viewer), oldLeft);

    // A plain decode failure nulls the pixmap but keeps the left label.
    ViewerTestAccess::loadImage(viewer, Fixtures::textAsImage(dir.path()));
    QVERIFY(ViewerTestAccess::originalPixmap(viewer).isNull());
    QCOMPARE(ViewerTestAccess::leftText(viewer), oldLeft);
}

void TestQuirks::quirk_Q10_proxyCacheTrustsAnyExistingFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool magick(bin.path(), "magick");
    magick.copyToArg(Fixtures::quadrantPng(dir.path()), 2);
    TestPath path(bin.path());

    const QString heic = QDir(dir.path()).filePath("cached.heic");
    QVERIFY(QFile::copy(Fixtures::quadrantPng(dir.path()), heic));

    // A garbage cache file is trusted forever: magick is never consulted.
    {
        QFile cache(proxyCachePath(heic));
        QVERIFY(cache.open(QIODevice::WriteOnly));
        cache.write("garbage");
    }
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    ViewerTestAccess::loadImage(viewer, heic);
    QCOMPARE(magick.callCount(), 0);
    QCOMPARE(ViewerTestAccess::imageWidget(viewer)->message(), QStringLiteral("Failed to load image: cached.heic"));
}

void TestQuirks::quirk_Q11_historyRewriteIncrementsAndLosesCorruptData()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString image = Fixtures::quadrantPng(dir.path());
    const QString key = QDir::toNativeSeparators(image);

    // Existing count is incremented on load.
    QDir().mkpath(QFileInfo(historyPath()).absolutePath());
    {
        QJsonObject history;
        history[key] = 4;
        QFile file(historyPath());
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(QJsonDocument(history).toJson());
    }
    AppConfig config_viewer(makeConfig({{"casualDirectories", dir.path()}}));
    ImageViewer viewer(config_viewer);
    viewer.startCasualBrowsing();
    QCOMPARE(readHistory().value(key).toInt(), 5);

    // A corrupt file is overwritten with only the current entry.
    {
        QFile file(historyPath());
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("not json");
    }
    AppConfig config_corruptViewer(makeConfig({{"casualDirectories", dir.path()}}));
    ImageViewer corruptViewer(config_corruptViewer);
    corruptViewer.startCasualBrowsing();
    QCOMPARE(ViewerTestAccess::statusText(corruptViewer), QStringLiteral("Error: Log file corrupted on read."));
    QCOMPARE(readHistory().size(), 1);
}

void TestQuirks::quirk_Q12_casualOrderingPathAndDuplicates()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Fixtures::quadrantPng(dir.path(), "a.png");
    Fixtures::quadrantPng(dir.path(), "b.png");
    QVERIFY(QDir(dir.path()).mkdir("sub"));
    Fixtures::quadrantPng(QDir(dir.path()).filePath("sub"), "nested.png");

    AppConfig config_viewer(makeConfig({{"casualDirectories", dir.path() + ";" + dir.path()}}));
    ImageViewer viewer(config_viewer);
    viewer.startCasualBrowsing();
    // Duplicate directories -> duplicate entries; non-recursive.
    QCOMPARE(ViewerTestAccess::images(viewer).size(), 4);

    // APPDATA (even on Linux) wins over AppDataLocation.
    QTemporaryDir appData;
    QVERIFY(appData.isValid());
    ScopedEnv env("APPDATA", appData.path());
    AppConfig config_appDataViewer(makeConfig({{"casualDirectories", dir.path()}}));
    ImageViewer appDataViewer(config_appDataViewer);
    appDataViewer.startCasualBrowsing();
    QCOMPARE(ViewerTestAccess::casualJsonPath(appDataViewer),
             QDir(appData.path()).filePath("imager/casual_browsing_mode_images.json"));
}

void TestQuirks::quirk_Q13_downloadNamingAndOverwrite()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString multiDot = Fixtures::quadrantPng(dir.path(), "my.photo.png");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({multiDot});

    ViewerTestAccess::download(viewer, false);
    ViewerTestAccess::download(viewer, false);
    // baseName() is everything before the FIRST dot.
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Downloaded to my_1.png"));

    // Save-As onto an existing path fails even after the overwrite confirmation.
    const QString existing = QDir(dir.path()).filePath("existing.png");
    {
        QFile file(existing);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("old");
    }
    UiDriver::autoAcceptSaveDialog(existing);
    QTest::keyClick(&viewer, Qt::Key_S, Qt::ControlModifier);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Download failed!"));

    QFile::remove(QDir(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)).filePath("my.photo.png"));
    QFile::remove(QDir(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)).filePath("my_1.png"));
}

void TestQuirks::quirk_Q14_copyUsesOriginalFileNotProxy()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    // The proxy produces a 4x4 image, different from the 8x8 source.
    FakeTool magick(bin.path(), "magick");
    magick.copyToArg(Fixtures::solidPng(dir.path(), 4, 4, Qt::green, "proxy.png"), 2);
    TestPath path(bin.path());

    const QString source = Fixtures::quadrantPng(dir.path(), "source.heic");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({source});
    QCOMPARE(ViewerTestAccess::originalPixmap(viewer).size(), QSize(4, 4)); // displayed via proxy

    QApplication::clipboard()->clear();
    ViewerTestAccess::copyImage(viewer);
    const QMimeData *mime = QApplication::clipboard()->mimeData();
    QVERIFY(mime);
    // Clipboard image data comes from the original file, not the proxy PNG.
    QCOMPARE(mime->imageData().value<QImage>().size(), QSize(8, 8));
    QCOMPARE(mime->urls(), QList<QUrl>{QUrl::fromLocalFile(source)});
}

void TestQuirks::quirk_Q15_statusIsNeverClearedByNavigation()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool gio(bin.path(), "gio");
    const QStringList files{Fixtures::quadrantPng(dir.path(), "a.png"), Fixtures::quadrantPng(dir.path(), "b.png")};
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages(files);
    viewer.show();
    QCoreApplication::processEvents();

    TestPath path(bin.path());
    ViewerTestAccess::deleteImage(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Deleted!"));
    viewer.nextImage();
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Deleted!")); // not cleared
}

void TestQuirks::quirk_Q16_commaValueAndDeleteCommandNotSplit()
{
    // Raw INI text: QSettings then parses "a,b" as a list, toString() is
    // empty, so the value is silently treated as unset. (A value written by
    // QSettings itself is escaped and read back as the plain string.)
    const QString path = QDir(waffleTestEnvironment().tempPath()).filePath("comma.ini");
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("k=a,b\n");
    }
    AppConfig config(path);
    QCOMPARE(config.value("k", "def"), QStringLiteral("def"));

    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool gio(bin.path(), "gio");
    TestPath testPath(bin.path());
    // deleteCommand is not split into arguments (editorCommand is).
    const Platform::DeleteOutcome outcome = Platform::deleteFile("x.png", QStringLiteral("gio trash"));
    QCOMPARE(outcome.status, Platform::DeleteOutcome::Error);
    QCOMPARE(outcome.message, QStringLiteral("Exe not found!"));
}

void TestQuirks::quirk_Q17_geometryPersistence()
{
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = QDir(dir.path()).filePath("config.ini");
        AppConfig config_viewer(path);
        ImageViewer viewer(config_viewer);
        viewer.showFullScreen();
        QCoreApplication::processEvents();
        QVERIFY(viewer.isFullScreen());
        const int width = viewer.width();
        viewer.close();
        // Fullscreen geometry is what gets saved (not the normal geometry).
        QSettings settings(path, QSettings::IniFormat);
        QCOMPARE(settings.value("Width").toInt(), width);
    }
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = QDir(dir.path()).filePath("config.ini");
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
    // A secondary-monitor position is pulled onto the primary screen.
    const StartupGeometry geometry = computeStartupGeometry(2500, 50, 800, 600, QRect(0, 0, 1920, 1080));
    QVERIFY(!geometry.maximized);
    QCOMPARE(geometry.rect, QRect(1219, 50, 800, 600));
}

void TestQuirks::quirk_Q18_dbusSendExitsZeroWithoutService()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool dbus(bin.path(), "dbus-send"); // exits 0 without contacting anything
    FakeTool xdg(bin.path(), "xdg-open");
    {
        TestPath path(bin.path());
        QCOMPARE(Platform::revealInFileManager("photo.png"), QString());
        QCOMPARE(xdg.callCount(), 0); // no fallback: dbus-send "succeeded"
    }
    {
        QTemporaryDir emptyBin;
        QVERIFY(emptyBin.isValid());
        TestPath path(emptyBin.path());
        // A nonexistent file also ends in the permanent-delete offer.
        QCOMPARE(Platform::deleteFile("definitely-missing.png", QString()).status,
                 Platform::DeleteOutcome::TrashUnavailable);
    }
}

void TestQuirks::quirk_Q19_f11UnboundAndNoReloadButton()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.resize(400, 300);
    viewer.show();
    viewer.showImages({Fixtures::quadrantPng(dir.path())});
    QCoreApplication::processEvents();

    QTest::keyClick(&viewer, Qt::Key_F11);
    QCoreApplication::processEvents();
    QVERIFY(!viewer.isFullScreen());

    // README drift: there is no reload button, reload is R or the context menu.
    QStringList buttonTexts;
    for (QPushButton *button : viewer.findChildren<QPushButton *>()) buttonTexts << button->text();
    QVERIFY(!buttonTexts.contains(QString::fromUtf8("\u21ba")));
}

void TestQuirks::quirk_Q20_supportedSuffixMayNotDecode()
{
    QVERIFY(isSupportedImageSuffix("psd"));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = Fixtures::textAsImage(dir.path(), "fake.psd");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});
    QCOMPARE(ViewerTestAccess::imageWidget(viewer)->message(), QStringLiteral("Failed to load image: fake.psd"));

#ifdef Q_OS_WIN
    QCOMPARE(Platform::defaultCasualDirectories(),
             QStringList{QStringLiteral("D:/deep/Pictures"), QStringLiteral("D:/deep/Pictures/memes")});
#endif
}

void TestQuirks::quirk_Q21_windowsArgvEncoding()
{
#ifdef Q_OS_WIN
    QSKIP("Manual Windows-only check: argv is decoded with fromLocal8Bit (ANSI code page).");
#else
    // On Linux fromLocal8Bit is UTF-8, so a UTF-8 file name round-trips intact.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString unicode = Fixtures::quadrantPng(dir.path(), QString::fromUtf8("naïve ü.png"));
    const QStringList resolved = resolveStartupImages({unicode});
    QCOMPARE(resolved.first(), unicode);
#endif
}

WAFFLE_TEST_MAIN(TestQuirks)
#include "tst_quirks.moc"
