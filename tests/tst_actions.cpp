#include "fileactions.h"
#include "imageviewer.h"

#include "support/fake_tool.h"
#include "support/fixtures.h"
#include "support/test_env.h"
#include "support/ui_driver.h"
#include "support/viewer_access.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMimeData>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace {

QString makeConfig(const QList<QPair<QString, QString>> &values = {})
{
    static int counter = 0;
    const QString path = QDir(waffleTestEnvironment().tempPath()).filePath(QString("actions-%1.ini").arg(++counter));
    QSettings settings(path, QSettings::IniFormat);
    for (const auto &pair : values) settings.setValue(pair.first, pair.second);
    settings.sync();
    return path;
}

QString desktopPath() { return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation); }

} // namespace

class TestActions : public QObject
{
    Q_OBJECT

private slots:
    // copyImage
    void copyImageClipboardContents();
    void copyImageProxyHasNoImageData();
    void copyImageEmptyListLeavesClipboard();
    void copyImageRepeated();

    // download
    void downloadToDesktopSequence();
    void downloadMultiDotAndSuffixlessNames();
    void downloadUpperCaseSuffixKept();
    void downloadMissingSourceFails();
    void downloadUnwritableDesktopFails();
    void downloadDesktopMissingFallsBackToHome();
    void saveAsWritesChosenPath();
    void saveAsCancelLeavesStatus();
    void saveAsOverwriteFails();
    void saveAsSourceEqualsDestination();

    // edit / reveal
    void editImageSuccessAndFailure();
    void openFileLocationSilentOnSuccess();
    void openFileLocationFailure();

    // delete
    void deleteSuccessKeepsList();
    void deleteCommandError();
    void deleteTrashUnavailableCancel();
    void deleteTrashUnavailableEscape();
    void deleteTrashUnavailableReturnIsCancel();
    void deleteTrashUnavailableYes();
    void deleteYesInReadOnlyDirectory();
    void deleteKeyAndButtonBothRoute();
    void deleteNoImagesIsNoOp();

    // reload
    void reloadShowsReloadedEvenIfLoadFails();

    // fake DialogProvider + pure helpers
    void deleteWithFakeProvider();
    void saveAsWithFakeProvider();
    void uniqueDestinationPure();
    void imageMimeDataPure();

    // string inventory
    void statusStringsExistInBinary();
};


// Injected instead of racing modal dialogs.
class FakeDialogProvider : public DialogProvider {
public:
    bool deleteAnswer = false;
    QString savePath;
    int deleteCalls = 0;
    int saveCalls = 0;
    QString lastDeleteFileName;
    QString lastSuggestedPath;

    bool confirmPermanentDelete(const QString &fileName, QWidget *) override
    {
        ++deleteCalls;
        lastDeleteFileName = fileName;
        return deleteAnswer;
    }
    QString askSaveFile(const QString &suggestedPath, QWidget *) override
    {
        ++saveCalls;
        lastSuggestedPath = suggestedPath;
        return savePath;
    }
};

// -------------------------------------------------------------------- copyImage

void TestActions::copyImageClipboardContents()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});
    QApplication::clipboard()->clear();

    ViewerTestAccess::copyImage(viewer);

    const QMimeData *mime = QApplication::clipboard()->mimeData();
    QVERIFY(mime);
    QCOMPARE(mime->urls(), QList<QUrl>{QUrl::fromLocalFile(file)});
    QCOMPARE(mime->text(), QDir::toNativeSeparators(file));
    QVERIFY(mime->hasImage());
    QCOMPARE(mime->imageData().value<QImage>(), QImage(file));
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Copied to clipboard!"));
}

void TestActions::copyImageProxyHasNoImageData()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    const QString png = Fixtures::quadrantPng(dir.path());
    FakeTool magick(bin.path(), "magick");
    magick.copyToArg(png, 2);
    TestPath path(bin.path());

    // Q14 pins "image data only when QImage can read the file". This Qt build
    // *does* have a HEIC plugin, so use a payload QImage cannot decode.
    const QString heic = QDir(dir.path()).filePath("undecodable.heic");
    {
        QFile file(heic);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not an image");
    }
    QVERIFY(QImage(heic).isNull());

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({heic});
    QVERIFY(!ViewerTestAccess::originalPixmap(viewer).isNull()); // proxy loaded it
    QApplication::clipboard()->clear();

    ViewerTestAccess::copyImage(viewer);
    const QMimeData *mime = QApplication::clipboard()->mimeData();
    QVERIFY(mime);
    QCOMPARE(mime->urls(), QList<QUrl>{QUrl::fromLocalFile(heic)});
    QVERIFY(!mime->hasImage());
    QVERIFY(mime->imageData().isNull());
}

void TestActions::copyImageEmptyListLeavesClipboard()
{
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    QApplication::clipboard()->setText(QStringLiteral("sentinel"));
    ViewerTestAccess::copyImage(viewer);
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("sentinel"));
}

void TestActions::copyImageRepeated()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    ViewerTestAccess::copyImage(viewer);
    const QList<QUrl> first = QApplication::clipboard()->mimeData()->urls();
    ViewerTestAccess::copyImage(viewer);
    QCOMPARE(QApplication::clipboard()->mimeData()->urls(), first);
}

// --------------------------------------------------------------------- download

void TestActions::downloadToDesktopSequence()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = Fixtures::quadrantPng(dir.path(), "a.png");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({source});

    ViewerTestAccess::download(viewer, false);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Downloaded to a.png"));
    QVERIFY(QFile::exists(QDir(desktopPath()).filePath("a.png")));

    ViewerTestAccess::download(viewer, false);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Downloaded to a_1.png"));
    ViewerTestAccess::download(viewer, false);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Downloaded to a_2.png"));

    // Gap filling: a_1 is free again.
    QVERIFY(QFile::remove(QDir(desktopPath()).filePath("a_1.png")));
    ViewerTestAccess::download(viewer, false);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Downloaded to a_1.png"));

    for (const char *name : {"a.png", "a_1.png", "a_2.png"}) QFile::remove(QDir(desktopPath()).filePath(QLatin1String(name)));
}

void TestActions::downloadMultiDotAndSuffixlessNames()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString multiDot = Fixtures::quadrantPng(dir.path(), "my.photo.png");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({multiDot});

    ViewerTestAccess::download(viewer, false); // my.photo.png
    ViewerTestAccess::download(viewer, false); // Q13: baseName() up to the first dot
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Downloaded to my_1.png"));
    QVERIFY(QFile::exists(QDir(desktopPath()).filePath("my_1.png")));

    // Suffix-less name gets a trailing dot.
    const QString noSuffix = QDir(dir.path()).filePath("name");
    {
        QFile file(noSuffix);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("x");
    }
    AppConfig config_viewer2(makeConfig());
    ImageViewer viewer2(config_viewer2);
    viewer2.showImages({noSuffix});
    ViewerTestAccess::download(viewer2, false); // name
    ViewerTestAccess::download(viewer2, false); // name_1.
    QCOMPARE(ViewerTestAccess::statusText(viewer2), QStringLiteral("Downloaded to name_1."));
    QVERIFY(QFile::exists(QDir(desktopPath()).filePath("name_1.")));

    for (const char *name : {"my.photo.png", "my_1.png", "name", "name_1."})
        QFile::remove(QDir(desktopPath()).filePath(QLatin1String(name)));
}

void TestActions::downloadUpperCaseSuffixKept()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = Fixtures::quadrantPng(dir.path(), "A.PNG");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({source});
    ViewerTestAccess::download(viewer, false);
    ViewerTestAccess::download(viewer, false);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Downloaded to A_1.PNG"));
    QFile::remove(QDir(desktopPath()).filePath("A.PNG"));
    QFile::remove(QDir(desktopPath()).filePath("A_1.PNG"));
}

void TestActions::downloadMissingSourceFails()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString missing = QDir(dir.path()).filePath("missing.png");

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({missing});
    ViewerTestAccess::download(viewer, false);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Download failed!"));
}

void TestActions::downloadUnwritableDesktopFails()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({source});

    QVERIFY(QFile::setPermissions(desktopPath(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    ViewerTestAccess::download(viewer, false);
    QVERIFY(QFile::setPermissions(desktopPath(), QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                                     | QFileDevice::ExeOwner));
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Download failed!"));
}

void TestActions::downloadDesktopMissingFallsBackToHome()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = Fixtures::quadrantPng(dir.path(), "home.png");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({source});

    QVERIFY(QDir(desktopPath()).removeRecursively());
    ViewerTestAccess::download(viewer, false);
    const QString expected = QDir(waffleTestEnvironment().homePath()).filePath("home.png");
    QVERIFY(QFile::exists(expected));
    QVERIFY(QDir().mkpath(desktopPath()));
    QFile::remove(expected);
    QFile::remove(QDir(desktopPath()).filePath("home.png"));
}

void TestActions::saveAsWritesChosenPath()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = Fixtures::quadrantPng(dir.path());
    const QString target = QDir(dir.path()).filePath("chosen-target.png");
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({source});

    UiDriver::autoAcceptSaveDialog(target);
    QTest::keyClick(&viewer, Qt::Key_S, Qt::ControlModifier);

    QVERIFY(QFile::exists(target));
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Downloaded to chosen-target.png"));
}

void TestActions::saveAsCancelLeavesStatus()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({source});
    const QString before = ViewerTestAccess::statusText(viewer);

    UiDriver::autoDismissModal(QStringLiteral("!escape"));
    QTest::keyClick(&viewer, Qt::Key_S, Qt::ControlModifier);
    QCOMPARE(ViewerTestAccess::statusText(viewer), before);
}

void TestActions::saveAsOverwriteFails()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = Fixtures::quadrantPng(dir.path());
    const QString target = QDir(dir.path()).filePath("existing.png");
    {
        QFile file(target);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("old");
    }
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({source});

    // Q13: QFile::copy does not overwrite, even after the dialog's confirmation.
    UiDriver::autoAcceptSaveDialog(target);
    QTest::keyClick(&viewer, Qt::Key_S, Qt::ControlModifier);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Download failed!"));
}

void TestActions::saveAsSourceEqualsDestination()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({source});

    UiDriver::autoAcceptSaveDialog(source);
    QTest::keyClick(&viewer, Qt::Key_S, Qt::ControlModifier);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Download failed!"));
}

// ---------------------------------------------------------------- edit / reveal

void TestActions::editImageSuccessAndFailure()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool xdg(bin.path(), "xdg-open");
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    {
        TestPath path(bin.path());
        ViewerTestAccess::editImage(viewer);
        QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Opened in editor"));
    }
    {
        QTemporaryDir emptyBin;
        QVERIFY(emptyBin.isValid());
        TestPath path(emptyBin.path());
        ViewerTestAccess::editImage(viewer);
        QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Fail: Could not launch xdg-open"));
    }
}

void TestActions::openFileLocationSilentOnSuccess()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool dbus(bin.path(), "dbus-send");
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    TestPath path(bin.path());
    ViewerTestAccess::openFileLocation(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QString());
    QCOMPARE(dbus.callCount(), 1);
}

void TestActions::openFileLocationFailure()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir emptyBin;
    QVERIFY(emptyBin.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    TestPath path(emptyBin.path());
    ViewerTestAccess::openFileLocation(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Fail: Could not launch xdg-open"));
}

// ----------------------------------------------------------------------- delete

void TestActions::deleteSuccessKeepsList()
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

    TestPath path(bin.path());
    ViewerTestAccess::deleteImage(viewer);

    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Deleted!"));
    // Q08: the entry and the pixmap stay.
    QCOMPARE(ViewerTestAccess::images(viewer), files);
    QVERIFY(!ViewerTestAccess::originalPixmap(viewer).isNull());
}

void TestActions::deleteCommandError()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool del(bin.path(), "fakedel");
    del.exitCode(3);
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig({{"deleteCommand", "fakedel"}}));
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    TestPath path(bin.path());
    ViewerTestAccess::deleteImage(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Fail: Exit code 3"));
}

void TestActions::deleteTrashUnavailableCancel()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir emptyBin;
    QVERIFY(emptyBin.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    TestPath path(emptyBin.path());
    UiDriver::autoDismissModal(QStringLiteral("Cancel"));
    ViewerTestAccess::deleteImage(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Delete cancelled"));
    QVERIFY(QFile::exists(file));
}

void TestActions::deleteTrashUnavailableEscape()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir emptyBin;
    QVERIFY(emptyBin.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    TestPath path(emptyBin.path());
    UiDriver::autoDismissModal(QStringLiteral("!escape"));
    ViewerTestAccess::deleteImage(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Delete cancelled"));
    QVERIFY(QFile::exists(file));
}

void TestActions::deleteTrashUnavailableReturnIsCancel()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir emptyBin;
    QVERIFY(emptyBin.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    TestPath path(emptyBin.path());
    UiDriver::autoDismissModal(); // Return activates the default button (Cancel)
    ViewerTestAccess::deleteImage(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Delete cancelled"));
    QVERIFY(QFile::exists(file));
}

void TestActions::deleteTrashUnavailableYes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir emptyBin;
    QVERIFY(emptyBin.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    TestPath path(emptyBin.path());
    UiDriver::autoDismissModal(QStringLiteral("Yes"));
    ViewerTestAccess::deleteImage(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Deleted!"));
    QVERIFY(!QFile::exists(file));
}

void TestActions::deleteYesInReadOnlyDirectory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir emptyBin;
    QVERIFY(emptyBin.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    TestPath path(emptyBin.path());
    QVERIFY(QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    UiDriver::autoDismissModal(QStringLiteral("Yes"));
    ViewerTestAccess::deleteImage(viewer);
    QVERIFY(QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                              | QFileDevice::ExeOwner));
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Fail: could not delete quad.png"));
    QVERIFY(QFile::exists(file));
}

void TestActions::deleteKeyAndButtonBothRoute()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool gio(bin.path(), "gio");
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});
    viewer.show();
    QCoreApplication::processEvents();

    TestPath path(bin.path());
    QTest::keyClick(&viewer, Qt::Key_Delete);
    QCOMPARE(gio.callCount(), 1);

    // The X button routes to the same handler.
    for (QPushButton *button : viewer.findChildren<QPushButton *>())
        if (button->text() == "X") QTest::mouseClick(button, Qt::LeftButton);
    QCOMPARE(gio.callCount(), 2);
}

void TestActions::deleteNoImagesIsNoOp()
{
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    ViewerTestAccess::deleteImage(viewer);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QString());
}

// ----------------------------------------------------------------------- reload

void TestActions::reloadShowsReloadedEvenIfLoadFails()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    // Break the file on disk, then reload.
    QFile broken(file);
    QVERIFY(broken.open(QIODevice::WriteOnly | QIODevice::Truncate));
    broken.write("not an image");
    broken.close();

    ViewerTestAccess::reload(viewer);
    // Q15: the status says Reloaded! even though loading failed.
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Reloaded!"));
}

void TestActions::deleteWithFakeProvider()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir emptyBin; // no gio/trash-put -> TrashUnavailable
    QVERIFY(emptyBin.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config(makeConfig());
    ImageViewer viewer(config);
    viewer.showImages({file});
    TestPath path(emptyBin.path());

    FakeDialogProvider fake;
    ViewerTestAccess::setDialogProvider(viewer, &fake);

    fake.deleteAnswer = false;
    ViewerTestAccess::deleteImage(viewer);
    QCOMPARE(fake.deleteCalls, 1);
    QCOMPARE(fake.lastDeleteFileName, QStringLiteral("quad.png"));
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Delete cancelled"));
    QVERIFY(QFile::exists(file));

    fake.deleteAnswer = true;
    ViewerTestAccess::deleteImage(viewer);
    QCOMPARE(fake.deleteCalls, 2);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Deleted!"));
    QVERIFY(!QFile::exists(file));
}

void TestActions::saveAsWithFakeProvider()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = Fixtures::quadrantPng(dir.path());
    AppConfig config(makeConfig());
    ImageViewer viewer(config);
    viewer.showImages({source});

    FakeDialogProvider fake;
    ViewerTestAccess::setDialogProvider(viewer, &fake);
    const QString target = QDir(dir.path()).filePath("chosen.png");
    fake.savePath = target;

    ViewerTestAccess::download(viewer, true);
    QCOMPARE(fake.saveCalls, 1);
    QCOMPARE(fake.lastSuggestedPath, source);
    QVERIFY(QFile::exists(target));
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Downloaded to chosen.png"));

    // Cancelling (empty answer) leaves the status alone.
    fake.savePath.clear();
    const QString before = ViewerTestAccess::statusText(viewer);
    ViewerTestAccess::download(viewer, true);
    QCOMPARE(fake.saveCalls, 2);
    QCOMPARE(ViewerTestAccess::statusText(viewer), before);
}

void TestActions::uniqueDestinationPure()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QCOMPARE(uniqueDestination(dir.path(), "a.png"), QDir(dir.path()).filePath("a.png"));
    for (const char *name : {"a.png", "a_1.png"}) {
        QFile file(QDir(dir.path()).filePath(QLatin1String(name)));
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
    QCOMPARE(uniqueDestination(dir.path(), "a.png"), QDir(dir.path()).filePath("a_2.png"));

    // Q13: baseName() stops at the first dot, suffix-less names get a trailing dot.
    {
        QFile file(QDir(dir.path()).filePath("my.photo.jpg"));
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
    QCOMPARE(uniqueDestination(dir.path(), "my.photo.jpg"), QDir(dir.path()).filePath("my_1.jpg"));
    {
        QFile file(QDir(dir.path()).filePath("name"));
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
    QCOMPARE(uniqueDestination(dir.path(), "name"), QDir(dir.path()).filePath("name_1."));
}

void TestActions::imageMimeDataPure()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());

    QScopedPointer<QMimeData> mime(imageMimeData(file));
    QCOMPARE(mime->urls(), QList<QUrl>{QUrl::fromLocalFile(file)});
    QCOMPARE(mime->text(), QDir::toNativeSeparators(file));
    QVERIFY(mime->hasImage());
    QCOMPARE(mime->imageData().value<QImage>(), QImage(file));
}

// -------------------------------------------------------------- string inventory

void TestActions::statusStringsExistInBinary()
{
    const QStringList messages{
        // imageviewer.h
        QStringLiteral("Waffle"),
        QStringLiteral("Downloaded to "),
        QStringLiteral("Download failed!"),
        QStringLiteral("Copied to clipboard!"),
        QStringLiteral("Reloaded!"),
        QStringLiteral("Opened in editor"),
        QStringLiteral("Fail: "),
        QStringLiteral("Deleted!"),
        QStringLiteral("Delete cancelled"),
        QStringLiteral("Fail: could not delete "),
        QStringLiteral("Failed to open file: "),
        QStringLiteral("Failed to convert %1 (check that ImageMagick is installed, or set magickPath in config.ini)"),
        QStringLiteral("Failed to load image: "),
        QStringLiteral("No casual images found."),
        QStringLiteral("Error: Cannot open log file for reading."),
        QStringLiteral("Error: Log file is corrupted (%1)."),
        QStringLiteral("Error: Log file corrupted on read."),
        QStringLiteral("Error: Cannot open log file."),
        QStringLiteral("Error: Failed to create log directory."),
        QStringLiteral("Error: Failed to write to log file."),
        QStringLiteral("Error: Cannot open log file to save."),
        QStringLiteral("Delete image"),
        QStringLiteral("The trash is not available for this location.\n\nDelete \"%1\" permanently?"),
        QStringLiteral("Save Image"),
        // platform.cpp
        QStringLiteral("Exe not found!"),
        QStringLiteral("Timed out"),
        QStringLiteral("Crashed"),
        QStringLiteral("Exit code %1"),
        QStringLiteral("Could not launch %1"),
        QStringLiteral("Could not launch explorer.exe"),
        QStringLiteral("unsupported platform"),
        QStringLiteral("%1 not found"),
        QStringLiteral("%1 timed out"),
        QStringLiteral("%1 failed (exit code %2)"),
        QStringLiteral("editorCommand is empty"),
        QStringLiteral("Could not launch xdg-open"),
    };

    QFile binary(QCoreApplication::applicationFilePath());
    QVERIFY(binary.open(QIODevice::ReadOnly));
    const QByteArray data = binary.readAll();

    for (const QString &message : messages) {
        const QByteArray utf8 = message.toUtf8();
        const QByteArray utf16(reinterpret_cast<const char *>(message.utf16()), message.size() * 2);
        QVERIFY2(data.contains(utf8) || data.contains(utf16), qPrintable(message));
    }
}

WAFFLE_TEST_MAIN(TestActions)
#include "tst_actions.moc"
