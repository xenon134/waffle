#include "imageviewer.h"

#include "support/fake_tool.h"
#include "support/fixtures.h"
#include "support/test_env.h"
#include "support/ui_driver.h"
#include "support/viewer_access.h"

#include <QClipboard>
#include <QDir>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>

namespace {

QString makeConfig()
{
    static int counter = 0;
    const QString path = QDir(waffleTestEnvironment().tempPath()).filePath(QString("nav-%1.ini").arg(++counter));
    QSettings settings(path, QSettings::IniFormat);
    settings.sync();
    return path;
}

// Toolbar buttons in table order.
QList<QPushButton *> toolbarButtons(ImageViewer &viewer)
{
    return ViewerTestAccess::bottomBar(viewer)->buttons();
}

QPushButton *buttonWithText(ImageViewer &viewer, const QString &text)
{
    for (QPushButton *button : toolbarButtons(viewer))
        if (button->text() == text) return button;
    return nullptr;
}

} // namespace

class TestNavigation : public QObject
{
    Q_OBJECT

private slots:
    void nextAndPreviousWrap();
    void noOpWithZeroOrOneImage();
    void indexLabel();
    void navigationResetsZoomToFit();
    void brokenEntryDoesNotBlock();
    void keyAutoRepeatNavigates();

    void keyTableOnEmptyViewer_data();
    void keyTableOnEmptyViewer();
    void ctrlCStillCopies();
    void unknownKeyIsNotAccepted();

    void toolbarInventory();
    void toolbarButtonsTriggerActions();
    void fullscreenButtonToggles();

    void contextMenuInventory();
    void contextMenuReload();
    void contextMenuOpenFileLocation();
    void contextMenuEscapeDoesNothing();
};

void TestNavigation::nextAndPreviousWrap()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList files{Fixtures::quadrantPng(dir.path(), "a.png"), Fixtures::quadrantPng(dir.path(), "b.png"),
                            Fixtures::quadrantPng(dir.path(), "c.png")};

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages(files);
    QCOMPARE(ViewerTestAccess::currentIndex(viewer), 0);

    viewer.previousImage();
    QCOMPARE(ViewerTestAccess::currentIndex(viewer), 2);
    viewer.nextImage();
    QCOMPARE(ViewerTestAccess::currentIndex(viewer), 0);
    viewer.nextImage();
    QCOMPARE(ViewerTestAccess::currentIndex(viewer), 1);
}

void TestNavigation::noOpWithZeroOrOneImage()
{
    AppConfig config_empty(makeConfig());
    ImageViewer empty(config_empty);
    empty.nextImage();
    empty.previousImage();
    QCOMPARE(ViewerTestAccess::currentIndex(empty), 0);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_single(makeConfig());
    ImageViewer single(config_single);
    single.showImages({Fixtures::quadrantPng(dir.path())});
    single.nextImage();
    single.previousImage();
    QCOMPARE(ViewerTestAccess::currentIndex(single), 0);
}

void TestNavigation::indexLabel()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList files{Fixtures::quadrantPng(dir.path(), "a.png"), Fixtures::quadrantPng(dir.path(), "b.png"),
                            Fixtures::quadrantPng(dir.path(), "c.png")};
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages(files);
    viewer.nextImage();
    QVERIFY2(ViewerTestAccess::leftText(viewer).startsWith("2/3   "), qPrintable(ViewerTestAccess::leftText(viewer)));
    viewer.previousImage();
    QVERIFY2(ViewerTestAccess::leftText(viewer).startsWith("1/3   "), qPrintable(ViewerTestAccess::leftText(viewer)));
}

void TestNavigation::navigationResetsZoomToFit()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({Fixtures::quadrantPng(dir.path(), "a.png"), Fixtures::quadrantPng(dir.path(), "b.png")});

    ViewerTestAccess::zoomOffset(viewer, 1, QPoint(5, 5));
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Custom);
    viewer.nextImage();
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Fit);
}

void TestNavigation::brokenEntryDoesNotBlock()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString good1 = Fixtures::quadrantPng(dir.path(), "a.png");
    const QString broken = Fixtures::textAsImage(dir.path(), "b.jpg");
    const QString good2 = Fixtures::quadrantPng(dir.path(), "c.png");

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({good1, broken, good2});

    viewer.nextImage(); // broken
    QCOMPARE(ViewerTestAccess::currentIndex(viewer), 1);
    viewer.nextImage(); // must still move on
    QCOMPARE(ViewerTestAccess::currentIndex(viewer), 2);
    QCOMPARE(viewer.windowTitle(), QStringLiteral("c.png - Waffle"));
}

void TestNavigation::keyAutoRepeatNavigates()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QStringList files{Fixtures::quadrantPng(dir.path(), "a.png"), Fixtures::quadrantPng(dir.path(), "b.png"),
                            Fixtures::quadrantPng(dir.path(), "c.png")};
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages(files);

    for (int repeat = 0; repeat < 2; ++repeat) {
        QKeyEvent event(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier, QString(), true);
        QApplication::sendEvent(&viewer, &event);
    }
    QCOMPARE(ViewerTestAccess::currentIndex(viewer), 2);
}

void TestNavigation::keyTableOnEmptyViewer_data()
{
    QTest::addColumn<int>("key");
    QTest::addColumn<Qt::KeyboardModifiers>("modifiers");

    QTest::newRow("Left") << int(Qt::Key_Left) << Qt::KeyboardModifiers(Qt::NoModifier);
    QTest::newRow("Right") << int(Qt::Key_Right) << Qt::KeyboardModifiers(Qt::NoModifier);
    QTest::newRow("Plus") << int(Qt::Key_Plus) << Qt::KeyboardModifiers(Qt::NoModifier);
    QTest::newRow("Minus") << int(Qt::Key_Minus) << Qt::KeyboardModifiers(Qt::NoModifier);
    QTest::newRow("1") << int(Qt::Key_1) << Qt::KeyboardModifiers(Qt::NoModifier);
    QTest::newRow("S") << int(Qt::Key_S) << Qt::KeyboardModifiers(Qt::NoModifier);
    QTest::newRow("Ctrl+S") << int(Qt::Key_S) << Qt::KeyboardModifiers(Qt::ControlModifier);
    QTest::newRow("C") << int(Qt::Key_C) << Qt::KeyboardModifiers(Qt::NoModifier);
    QTest::newRow("R") << int(Qt::Key_R) << Qt::KeyboardModifiers(Qt::NoModifier);
    QTest::newRow("E") << int(Qt::Key_E) << Qt::KeyboardModifiers(Qt::NoModifier);
    QTest::newRow("Delete") << int(Qt::Key_Delete) << Qt::KeyboardModifiers(Qt::NoModifier);
}

void TestNavigation::keyTableOnEmptyViewer()
{
    QFETCH(int, key);
    QFETCH(Qt::KeyboardModifiers, modifiers);

    QTemporaryDir bin; // no shell tools available at all
    QVERIFY(bin.isValid());
    TestPath path(bin.path());

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.show();
    QCoreApplication::processEvents();

    QTest::keyClick(&viewer, Qt::Key(key), modifiers);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QString());
    QCOMPARE(ViewerTestAccess::currentIndex(viewer), 0);
}

void TestNavigation::ctrlCStillCopies()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({file});

    QApplication::clipboard()->clear();
    QTest::keyClick(&viewer, Qt::Key_C, Qt::ControlModifier);
    QVERIFY(QApplication::clipboard()->mimeData() != nullptr);
    QCOMPARE(QApplication::clipboard()->mimeData()->urls(), QList<QUrl>{QUrl::fromLocalFile(file)});
}

void TestNavigation::unknownKeyIsNotAccepted()
{
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    QKeyEvent event(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier);
    QApplication::sendEvent(&viewer, &event);
    QVERIFY(!event.isAccepted());
}

void TestNavigation::toolbarInventory()
{
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);

    const QStringList expected{QString::fromUtf8("\u2190"), QString::fromUtf8("\u26f6"), "1:1",
                               QString::fromUtf8("\U0001F512"),
                               QString::fromUtf8("\u2398"), QString::fromUtf8("\u270e"), "X",
                               QString::fromUtf8("\u2192"), QString::fromUtf8("\u2922")};
    QStringList actual;
    for (QPushButton *button : toolbarButtons(viewer)) actual << button->text();
    QCOMPARE(actual, expected);

    for (QPushButton *button : toolbarButtons(viewer)) QCOMPARE(button->focusPolicy(), Qt::NoFocus);
}

void TestNavigation::toolbarButtonsTriggerActions()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool xdg(bin.path(), "xdg-open");
    FakeTool gio(bin.path(), "gio");
    TestPath path(bin.path());

    const QStringList files{Fixtures::quadrantPng(dir.path(), "a.png"), Fixtures::quadrantPng(dir.path(), "b.png")};
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages(files);
    viewer.show();
    QCoreApplication::processEvents();

    QTest::mouseClick(buttonWithText(viewer, QString::fromUtf8("\u2192")), Qt::LeftButton);
    QCOMPARE(ViewerTestAccess::currentIndex(viewer), 1);
    QTest::mouseClick(buttonWithText(viewer, QString::fromUtf8("\u2190")), Qt::LeftButton);
    QCOMPARE(ViewerTestAccess::currentIndex(viewer), 0);

    QTest::mouseClick(buttonWithText(viewer, "1:1"), Qt::LeftButton);
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::One);
    QTest::mouseClick(buttonWithText(viewer, QString::fromUtf8("\u26f6")), Qt::LeftButton);
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Fit);

    QApplication::clipboard()->clear();
    QTest::mouseClick(buttonWithText(viewer, QString::fromUtf8("\u2398")), Qt::LeftButton);
    QVERIFY(QApplication::clipboard()->mimeData() != nullptr);

    QTest::mouseClick(buttonWithText(viewer, QString::fromUtf8("\u270e")), Qt::LeftButton);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Opened in editor"));

    QTest::mouseClick(buttonWithText(viewer, "X"), Qt::LeftButton);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Deleted!"));
}

void TestNavigation::fullscreenButtonToggles()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({Fixtures::quadrantPng(dir.path())});
    viewer.show();
    QCoreApplication::processEvents();

    QPushButton *fullscreen = buttonWithText(viewer, QString::fromUtf8("\u2922"));
    if (!fullscreen) {
        // Locate by object name; the label may render differently.
        for (QPushButton *button : toolbarButtons(viewer))
            if (button->objectName() == QLatin1String("fullscreenButton")) fullscreen = button;
    }
    QVERIFY(fullscreen);
    QVERIFY(!viewer.isFullScreen());

    QTest::mouseClick(fullscreen, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(viewer.isFullScreen());

    QTest::mouseClick(fullscreen, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(!viewer.isFullScreen());
}

void TestNavigation::contextMenuInventory()
{
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({Fixtures::quadrantPng(waffleTestEnvironment().tempPath())});
    viewer.show();
    QCoreApplication::processEvents();

    QStringList captured;
    UiDriver::autoPickMenu(QStringLiteral("Reload"), &captured);
    QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(10, 10),
                            ViewerTestAccess::scrollArea(viewer)->viewport()->mapToGlobal(QPoint(10, 10)));
    QApplication::sendEvent(ViewerTestAccess::scrollArea(viewer)->viewport(), &event);

    QCOMPARE(captured, QStringList({"Open file location", "Reload"}));
}

void TestNavigation::contextMenuReload()
{
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({Fixtures::quadrantPng(waffleTestEnvironment().tempPath())});
    viewer.show();
    QCoreApplication::processEvents();

    UiDriver::autoPickMenu(QStringLiteral("Reload"));
    QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(10, 10),
                            ViewerTestAccess::scrollArea(viewer)->viewport()->mapToGlobal(QPoint(10, 10)));
    QApplication::sendEvent(ViewerTestAccess::scrollArea(viewer)->viewport(), &event);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QStringLiteral("Reloaded!"));
}

void TestNavigation::contextMenuOpenFileLocation()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());
    FakeTool dbus(bin.path(), "dbus-send");
    TestPath path(bin.path());

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({Fixtures::quadrantPng(waffleTestEnvironment().tempPath())});
    viewer.show();
    QCoreApplication::processEvents();

    UiDriver::autoPickMenu(QStringLiteral("Open file location"));
    QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(10, 10),
                            ViewerTestAccess::scrollArea(viewer)->viewport()->mapToGlobal(QPoint(10, 10)));
    QApplication::sendEvent(ViewerTestAccess::scrollArea(viewer)->viewport(), &event);
    QCOMPARE(dbus.callCount(), 1);
}

void TestNavigation::contextMenuEscapeDoesNothing()
{
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.showImages({Fixtures::quadrantPng(waffleTestEnvironment().tempPath())});
    viewer.show();
    QCoreApplication::processEvents();

    UiDriver::autoEscapeMenu();
    QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(10, 10),
                            ViewerTestAccess::scrollArea(viewer)->viewport()->mapToGlobal(QPoint(10, 10)));
    QApplication::sendEvent(ViewerTestAccess::scrollArea(viewer)->viewport(), &event);
    QCOMPARE(ViewerTestAccess::statusText(viewer), QString());
}

WAFFLE_TEST_MAIN(TestNavigation)
#include "tst_navigation.moc"
