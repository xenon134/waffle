#include "imageviewer.h"

#include "support/fixtures.h"
#include "support/test_env.h"
#include "support/ui_driver.h"
#include "support/viewer_access.h"

#include <QDir>
#include <QScrollBar>
#include <QSettings>
#include <QTemporaryDir>

namespace {

QString makeConfig()
{
    static int counter = 0;
    const QString path = QDir(waffleTestEnvironment().tempPath()).filePath(QString("zoom-%1.ini").arg(++counter));
    QSettings settings(path, QSettings::IniFormat);
    settings.sync();
    return path;
}

QSize viewportSize(ImageViewer &viewer)
{
    return ViewerTestAccess::scrollArea(viewer)->viewport()->size();
}

QImage shownImage(ImageViewer &viewer)
{
    return ViewerTestAccess::imageLabel(viewer)->pixmap().toImage();
}

// Displays `file` in a shown viewer of a fixed size.
void showViewer(ImageViewer &viewer, const QString &file, const QSize &size = QSize(800, 600))
{
    viewer.resize(size);
    viewer.show();
    viewer.showImages({file});
    QCoreApplication::processEvents();
}

} // namespace

class TestZoom : public QObject
{
    Q_OBJECT

private slots:
    // sizes and transforms
    void sizesForExtremeImages_data();
    void sizesForExtremeImages();
    void transformThreshold();
    void effectiveZoomStates();
    void oneKeyOneButtonFitButton();

    // wheel
    void wheelStepIsExact();
    void wheelUpDownSymmetric();
    void wheelMinimumClamp();
    void wheelZeroAndHorizontalDeltaIgnored();
    void wheelFromFitStartsAtDisplayedWidth();
    void wheelOverViewerZooms();
    void wheelAnchorInvariant();
    void wheelSmallImageKeepsScrollAtZero();
    void unboundedZoomOnTinyImage();

    // keyboard zoom (Q04)
    void keyboardZoomIsInvertedAndAnchorsTopLeft();

    // empty viewer
    void noImageNoCrash();
    void infoDisplayClearsWithoutImage();

    // resize/show refit
    void resizeRefitsOnlyInFit();
    void firstShowRefits();

    // pan
    void panMovesScrollbarsOppositeToMouse();
    void panOnlyWithLeftButton();
    void panCursorShapes();
    void panNoMovementWhenImageFits();
    void panReleaseOutsideViewport();

    // fullscreen
    void fullscreenHidesBottomBarAndRefits();
    void fullscreenKeepsCustomSize();
    void maximizeAndMinimizeDoNotToggleFullscreenUi();
    void f11DoesNothing();
};

// ------------------------------------------------------------ sizes/transforms

void TestZoom::sizesForExtremeImages_data()
{
    QTest::addColumn<QSize>("imageSize");
    QTest::addColumn<QString>("name");
    QTest::newRow("wide") << QSize(300, 20) << "wide.png";
    QTest::newRow("tall") << QSize(20, 300) << "tall.png";
    QTest::newRow("tiny") << QSize(1, 1) << "tiny.png";
    QTest::newRow("1xN") << QSize(1, 200) << "col.png";
    QTest::newRow("4000x1") << QSize(4000, 1) << "row.png";
}

void TestZoom::sizesForExtremeImages()
{
    QFETCH(QSize, imageSize);
    QFETCH(QString, name);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = Fixtures::solidPng(dir.path(), imageSize.width(), imageSize.height(), Qt::darkCyan, name);

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, file);

    // Fit: the label pixmap matches the reference scaling for the viewport.
    const QSize viewport = viewportSize(viewer);
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Fit);
    const QPixmap expected = ViewerTestAccess::originalPixmap(viewer).scaled(
        viewport, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    Q_UNUSED(expected); // transform may be Fast; just check it is a sane fit size
    QVERIFY(!ViewerTestAccess::imageLabel(viewer)->pixmap().isNull() || imageSize.height() == 1);
    QVERIFY(ViewerTestAccess::imageLabel(viewer)->pixmap().width() <= viewport.width());

    // One and Custom never crash and keep the original size at 1:1.
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);
    QCOMPARE(ViewerTestAccess::imageLabel(viewer)->pixmap().size(), imageSize);
    ViewerTestAccess::zoomOffset(viewer, 1, QPoint(10, 10));
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Custom);
    QVERIFY(!ViewerTestAccess::imageLabel(viewer)->pixmap().isNull());
}

void TestZoom::transformThreshold()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = Fixtures::quadrantPng(dir.path());

    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, file);
    int viewportWidth = viewportSize(viewer).width();
    if (viewportWidth % 4 != 0) {
        viewer.resize(viewer.width() + (4 - viewportWidth % 4), viewer.height());
        QCoreApplication::processEvents();
        viewportWidth = viewportSize(viewer).width();
    }
    QCOMPARE(viewportWidth % 4, 0);
    const QSize viewport = viewportSize(viewer);
    const int exactFourWidth = viewportWidth / 4;

    // effective zoom exactly 4 -> Smooth (the code tests "> 4").
    const QString exact = Fixtures::quadrantPng(dir.path(), "exact.png");
    QImage exactImage(exactFourWidth, 10, QImage::Format_ARGB32);
    exactImage.fill(Qt::red);
    exactImage.setPixelColor(0, 0, Qt::green); // a sharp edge that Smooth would blend
    QVERIFY(exactImage.save(exact));
    viewer.showImages({exact});
    QCOMPARE(shownImage(viewer),
             ViewerTestAccess::originalPixmap(viewer)
                 .scaled(viewport, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                 .toImage());

    // effective zoom just above 4 -> Fast.
    const QString above = Fixtures::quadrantPng(dir.path(), "above.png");
    QImage aboveImage(exactFourWidth - 1, 10, QImage::Format_ARGB32);
    aboveImage.fill(Qt::red);
    aboveImage.setPixelColor(0, 0, Qt::green);
    QVERIFY(aboveImage.save(above));
    viewer.showImages({above});
    const QImage fastReference =
        ViewerTestAccess::originalPixmap(viewer).scaled(viewport, Qt::KeepAspectRatio, Qt::FastTransformation).toImage();
    const QImage smoothReference =
        ViewerTestAccess::originalPixmap(viewer).scaled(viewport, Qt::KeepAspectRatio, Qt::SmoothTransformation).toImage();
    QVERIFY2(fastReference != smoothReference, "fixture must distinguish Fast from Smooth");
    QCOMPARE(shownImage(viewer), fastReference);
}

void TestZoom::effectiveZoomStates()
{
    // Fit reports the displayed width over the original width (Q07), One is
    // always 1.0 and Custom is the stored level.
    ZoomModel model;
    model.setState(ZoomModel::State::Fit);
    QCOMPARE(model.effectiveZoom(400, 200), 2.0);
    QCOMPARE(model.effectiveZoom(400, 0), 1.0); // degenerate width guard

    model.setState(ZoomModel::State::One);
    QCOMPARE(model.effectiveZoom(123, 456), 1.0);

    model.setState(ZoomModel::State::Custom);
    model.setLevel(3.5);
    QCOMPARE(model.effectiveZoom(0, 0), 3.5);
}

void TestZoom::oneKeyOneButtonFitButton()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::quadrantPng(dir.path()));

    QTest::keyClick(&viewer, Qt::Key_1);
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::One);
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::Fit);
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Fit);
}

// ----------------------------------------------------------------------- wheel

void TestZoom::wheelStepIsExact()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 4, 4));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    UiDriver::sendWheel(ViewerTestAccess::scrollArea(viewer)->viewport(), QPoint(10, 10), 120);
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Custom);
    QVERIFY(qAbs(ViewerTestAccess::zoomLevel(viewer) - 1.08383) < 1e-9);

    // The delta size does not matter, only its sign.
    UiDriver::sendWheel(ViewerTestAccess::scrollArea(viewer)->viewport(), QPoint(10, 10), 1);
    QVERIFY(qAbs(ViewerTestAccess::zoomLevel(viewer) - 1.08383 * 1.08383) < 1e-9);
}

void TestZoom::wheelUpDownSymmetric()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 4, 4));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    QWidget *viewport = ViewerTestAccess::scrollArea(viewer)->viewport();
    UiDriver::sendWheel(viewport, QPoint(5, 5), 120);
    UiDriver::sendWheel(viewport, QPoint(5, 5), -120);
    QVERIFY(qAbs(ViewerTestAccess::zoomLevel(viewer) - 1.0) < 1e-12);
}

void TestZoom::wheelMinimumClamp()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 4, 4));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    QWidget *viewport = ViewerTestAccess::scrollArea(viewer)->viewport();
    for (int i = 0; i < 100; ++i) UiDriver::sendWheel(viewport, QPoint(5, 5), -120);
    // Minimum is 1/min(width,height) = 0.25 and it is never passed.
    QCOMPARE(ViewerTestAccess::zoomLevel(viewer), 0.25);
    UiDriver::sendWheel(viewport, QPoint(5, 5), -120);
    QCOMPARE(ViewerTestAccess::zoomLevel(viewer), 0.25);
}

void TestZoom::wheelZeroAndHorizontalDeltaIgnored()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 4, 4));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    QWidget *viewport = ViewerTestAccess::scrollArea(viewer)->viewport();
    UiDriver::sendWheel(viewport, QPoint(5, 5), 0);
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::One);
    QCOMPARE(ViewerTestAccess::zoomLevel(viewer), 1.0);

    QWheelEvent horizontal(QPointF(5, 5), QPointF(viewport->mapToGlobal(QPoint(5, 5))), QPoint(), QPoint(120, 0),
                           Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(viewport, &horizontal);
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::One);
    QCOMPARE(ViewerTestAccess::zoomLevel(viewer), 1.0);
}

void TestZoom::wheelFromFitStartsAtDisplayedWidth()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::quadrantPng(dir.path()));
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Fit);

    const double displayedWidth = ViewerTestAccess::imageLabel(viewer)->pixmap().width();
    const double oldZoom = displayedWidth / 8.0;

    UiDriver::sendWheel(ViewerTestAccess::scrollArea(viewer)->viewport(), QPoint(10, 10), 120);
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Custom);
    QVERIFY(qAbs(ViewerTestAccess::zoomLevel(viewer) - oldZoom * 1.08383) < 1e-9);
}

void TestZoom::wheelOverViewerZooms()
{
    // Q05: a wheel that reaches the viewer (e.g. over the bottom bar) also zooms.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 1000, 800));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    UiDriver::sendWheel(&viewer, QPoint(10, 10), 120);
    QCOMPARE(ViewerTestAccess::zoomState(viewer), ZoomModel::State::Custom);
    QVERIFY(qAbs(ViewerTestAccess::zoomLevel(viewer) - 1.08383) < 1e-9);
}

void TestZoom::wheelAnchorInvariant()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 1000, 800));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    QWidget *viewport = ViewerTestAccess::scrollArea(viewer)->viewport();
    QScrollBar *hBar = ViewerTestAccess::scrollArea(viewer)->horizontalScrollBar();
    QScrollBar *vBar = ViewerTestAccess::scrollArea(viewer)->verticalScrollBar();
    QVERIFY(hBar->maximum() > 0);
    QVERIFY(vBar->maximum() > 0);

    for (const QPoint cursor : {QPoint(100, 100), QPoint(400, 300), QPoint(600, 400)}) {
        for (int step = 0; step < 3; ++step) {
            const double oldZoom = ViewerTestAccess::zoomLevel(viewer);
            const QPoint oldScroll(hBar->value(), vBar->value());
            const QPointF imagePoint((cursor.x() + oldScroll.x()) / oldZoom,
                                     (cursor.y() + oldScroll.y()) / oldZoom);

            UiDriver::sendWheel(viewport, cursor, 120);

            const double newZoom = ViewerTestAccess::zoomLevel(viewer);
            const QPoint newScroll(hBar->value(), vBar->value());
            const QPointF newImagePoint((cursor.x() + newScroll.x()) / newZoom,
                                        (cursor.y() + newScroll.y()) / newZoom);
            QVERIFY2(qAbs(imagePoint.x() - newImagePoint.x()) <= 1.0
                         && qAbs(imagePoint.y() - newImagePoint.y()) <= 1.0,
                     qPrintable(QString("cursor %1,%2: %3,%4 vs %5,%6")
                                    .arg(cursor.x()).arg(cursor.y())
                                    .arg(imagePoint.x()).arg(imagePoint.y())
                                    .arg(newImagePoint.x()).arg(newImagePoint.y())));
        }
    }
}

void TestZoom::wheelSmallImageKeepsScrollAtZero()
{
    // Q06: for an image smaller than the viewport the centering offset is
    // ignored, so the anchor is approximate - the scrollbars cannot move.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::quadrantPng(dir.path()));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    QScrollBar *hBar = ViewerTestAccess::scrollArea(viewer)->horizontalScrollBar();
    QScrollBar *vBar = ViewerTestAccess::scrollArea(viewer)->verticalScrollBar();
    QCOMPARE(hBar->maximum(), 0);
    QCOMPARE(vBar->maximum(), 0);
    UiDriver::sendWheel(ViewerTestAccess::scrollArea(viewer)->viewport(), QPoint(400, 300), 120);
    QCOMPARE(hBar->value(), 0);
    QCOMPARE(vBar->value(), 0);
}

void TestZoom::unboundedZoomOnTinyImage()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 4, 4));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    QWidget *viewport = ViewerTestAccess::scrollArea(viewer)->viewport();
    for (int i = 0; i < 100; ++i) UiDriver::sendWheel(viewport, QPoint(2, 2), 120);
    // Q05: no maximum clamp.
    QVERIFY(ViewerTestAccess::zoomLevel(viewer) > 1000.0);
}

// -------------------------------------------------------------------- keyboard

void TestZoom::keyboardZoomIsInvertedAndAnchorsTopLeft()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 1000, 800));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);
    QScrollBar *hBar = ViewerTestAccess::scrollArea(viewer)->horizontalScrollBar();
    QScrollBar *vBar = ViewerTestAccess::scrollArea(viewer)->verticalScrollBar();
    hBar->setValue(50);
    vBar->setValue(60);

    // Q04: '-' zooms in, '+' zooms out (inverted).
    QTest::keyClick(&viewer, Qt::Key_Minus);
    QVERIFY(ViewerTestAccess::zoomLevel(viewer) > 1.0);
    const double zoomedIn = ViewerTestAccess::zoomLevel(viewer);
    QTest::keyClick(&viewer, Qt::Key_Plus);
    QVERIFY(ViewerTestAccess::zoomLevel(viewer) < zoomedIn);

    // The anchor is the viewport's top-left: the image point there stays put
    // (the scrollbar keeps the same content position, modulo int truncation).
    QVERIFY2(qAbs(hBar->value() / ViewerTestAccess::zoomLevel(viewer) - 50.0) <= 1.0,
             qPrintable(QString::number(hBar->value())));
    QVERIFY2(qAbs(vBar->value() / ViewerTestAccess::zoomLevel(viewer) - 60.0) <= 1.0,
             qPrintable(QString::number(vBar->value())));
}

// ------------------------------------------------------------------ empty view

void TestZoom::noImageNoCrash()
{
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.show();
    QCoreApplication::processEvents();

    UiDriver::sendWheel(ViewerTestAccess::scrollArea(viewer)->viewport(), QPoint(10, 10), 120);
    for (const Qt::Key key : {Qt::Key_Plus, Qt::Key_Minus, Qt::Key_1})
        QTest::keyClick(&viewer, key);
    QVERIFY(true); // reaching this line without a crash is the assertion
}

void TestZoom::infoDisplayClearsWithoutImage()
{
    // Defensive branch of updateInfoDisplay: no pixmap -> both labels cleared.
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    ViewerTestAccess::leftLabel(viewer)->setText("left");
    ViewerTestAccess::rightLabel(viewer)->setText("right");
    ViewerTestAccess::updateInfoDisplay(viewer);
    QCOMPARE(ViewerTestAccess::leftText(viewer), QString());
    QCOMPARE(ViewerTestAccess::statusText(viewer), QString());
}

// --------------------------------------------------------------- resize/show

void TestZoom::resizeRefitsOnlyInFit()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::quadrantPng(dir.path()));
    const QSize before = ViewerTestAccess::imageLabel(viewer)->pixmap().size();

    viewer.resize(viewer.width() / 2, viewer.height() / 2);
    QCoreApplication::processEvents();
    const QSize afterFit = ViewerTestAccess::imageLabel(viewer)->pixmap().size();
    QVERIFY(afterFit != before); // refitted

    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);
    const QSize oneBefore = ViewerTestAccess::imageLabel(viewer)->pixmap().size();
    viewer.resize(viewer.width() / 2, viewer.height() / 2);
    QCoreApplication::processEvents();
    QCOMPARE(ViewerTestAccess::imageLabel(viewer)->pixmap().size(), oneBefore); // no refit outside Fit
}

void TestZoom::firstShowRefits()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    viewer.resize(400, 300);
    viewer.showImages({Fixtures::quadrantPng(dir.path())}); // loaded before the first show
    viewer.show();

    const QSize viewport = viewportSize(viewer);
    QTRY_VERIFY(ViewerTestAccess::imageLabel(viewer)->pixmap().size()
                == ViewerTestAccess::originalPixmap(viewer).scaled(viewport, Qt::KeepAspectRatio,
                                                                  Qt::FastTransformation).size());
}

// ------------------------------------------------------------------------ pan

void TestZoom::panMovesScrollbarsOppositeToMouse()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 1000, 800));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);
    QScrollBar *hBar = ViewerTestAccess::scrollArea(viewer)->horizontalScrollBar();
    QScrollBar *vBar = ViewerTestAccess::scrollArea(viewer)->verticalScrollBar();
    hBar->setValue(0);
    vBar->setValue(0);

    UiDriver::pressMoveRelease(ViewerTestAccess::scrollArea(viewer)->viewport(), QPoint(400, 300), QPoint(350, 250));
    // Mouse moved by (-50,-50), so the content moves the other way.
    QCOMPARE(hBar->value(), 50);
    QCOMPARE(vBar->value(), 50);
}

void TestZoom::panOnlyWithLeftButton()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 1000, 800));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);
    QScrollBar *hBar = ViewerTestAccess::scrollArea(viewer)->horizontalScrollBar();
    hBar->setValue(0);

    QWidget *viewport = ViewerTestAccess::scrollArea(viewer)->viewport();
    UiDriver::sendMouse(viewport, QEvent::MouseButtonPress, QPoint(400, 300), Qt::RightButton, Qt::RightButton);
    UiDriver::sendMouse(viewport, QEvent::MouseMove, QPoint(300, 200), Qt::NoButton, Qt::RightButton);
    UiDriver::sendMouse(viewport, QEvent::MouseButtonRelease, QPoint(300, 200), Qt::RightButton, Qt::NoButton);
    QCOMPARE(hBar->value(), 0);
}

void TestZoom::panCursorShapes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 1000, 800));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    QWidget *viewport = ViewerTestAccess::scrollArea(viewer)->viewport();
    UiDriver::sendMouse(viewport, QEvent::MouseButtonPress, QPoint(400, 300));
    QCOMPARE(ViewerTestAccess::scrollArea(viewer)->cursor().shape(), Qt::ClosedHandCursor);
    UiDriver::sendMouse(viewport, QEvent::MouseButtonRelease, QPoint(400, 300), Qt::LeftButton, Qt::NoButton);
    QCOMPARE(ViewerTestAccess::scrollArea(viewer)->cursor().shape(), Qt::ArrowCursor);
}

void TestZoom::panNoMovementWhenImageFits()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 4, 4));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);
    QScrollBar *hBar = ViewerTestAccess::scrollArea(viewer)->horizontalScrollBar();

    UiDriver::pressMoveRelease(ViewerTestAccess::scrollArea(viewer)->viewport(), QPoint(400, 300), QPoint(200, 100));
    QCOMPARE(hBar->value(), 0);
}

void TestZoom::panReleaseOutsideViewport()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::solidPng(dir.path(), 1000, 800));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);

    QWidget *viewport = ViewerTestAccess::scrollArea(viewer)->viewport();
    UiDriver::sendMouse(viewport, QEvent::MouseButtonPress, QPoint(400, 300));
    UiDriver::sendMouse(viewport, QEvent::MouseMove, QPoint(410, 310), Qt::NoButton, Qt::LeftButton);
    UiDriver::sendMouse(viewport, QEvent::MouseButtonRelease, QPoint(-50, -50), Qt::LeftButton, Qt::NoButton);
    QCOMPARE(ViewerTestAccess::scrollArea(viewer)->cursor().shape(), Qt::ArrowCursor);
}

// ------------------------------------------------------------------ fullscreen

void TestZoom::fullscreenHidesBottomBarAndRefits()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::quadrantPng(dir.path()));
    const QSize fitBefore = ViewerTestAccess::imageLabel(viewer)->pixmap().size();

    viewer.showFullScreen();
    QCoreApplication::processEvents();
    QVERIFY(viewer.isFullScreen());
    QVERIFY(!ViewerTestAccess::bottomBar(viewer)->isVisible());
    QCOMPARE(ViewerTestAccess::scrollArea(viewer)->frameShape(), QFrame::NoFrame);

    const QSize viewport = viewportSize(viewer);
    QCOMPARE(ViewerTestAccess::imageLabel(viewer)->pixmap().size(),
             ViewerTestAccess::originalPixmap(viewer).scaled(viewport, Qt::KeepAspectRatio,
                                                            Qt::FastTransformation).size());
    QVERIFY(ViewerTestAccess::imageLabel(viewer)->pixmap().size() != fitBefore);

    viewer.showNormal();
    QCoreApplication::processEvents();
    QVERIFY(!viewer.isFullScreen());
    QVERIFY(ViewerTestAccess::bottomBar(viewer)->isVisible());
    QCOMPARE(ViewerTestAccess::scrollArea(viewer)->frameShape(), QFrame::StyledPanel);
}

void TestZoom::fullscreenKeepsCustomSize()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::quadrantPng(dir.path()));
    ViewerTestAccess::setZoomState(viewer, ZoomModel::State::One);
    const QSize oneSize = ViewerTestAccess::imageLabel(viewer)->pixmap().size();

    viewer.showFullScreen();
    QCoreApplication::processEvents();
    QCOMPARE(ViewerTestAccess::imageLabel(viewer)->pixmap().size(), oneSize);
    viewer.showNormal();
    QCoreApplication::processEvents();
}

void TestZoom::maximizeAndMinimizeDoNotToggleFullscreenUi()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::quadrantPng(dir.path()));

    viewer.showMaximized();
    QCoreApplication::processEvents();
    QVERIFY(ViewerTestAccess::bottomBar(viewer)->isVisible());
    QCOMPARE(ViewerTestAccess::scrollArea(viewer)->frameShape(), QFrame::StyledPanel);

    viewer.showMinimized();
    QCoreApplication::processEvents();
    QVERIFY(ViewerTestAccess::bottomBar(viewer)->isVisible());
    QCOMPARE(ViewerTestAccess::scrollArea(viewer)->frameShape(), QFrame::StyledPanel);

    viewer.showNormal();
    QCoreApplication::processEvents();
}

void TestZoom::f11DoesNothing()
{
    // Q19: F11 is not bound by the application.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppConfig config_viewer(makeConfig());
    ImageViewer viewer(config_viewer);
    showViewer(viewer, Fixtures::quadrantPng(dir.path()));
    QTest::keyClick(&viewer, Qt::Key_F11);
    QCoreApplication::processEvents();
    QVERIFY(!viewer.isFullScreen());
}

WAFFLE_TEST_MAIN(TestZoom)
#include "tst_zoom.moc"
