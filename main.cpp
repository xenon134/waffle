#include "imageviewer.h"
#include "imagelist.h"
#include "startup.h"

#include <QApplication>
#include <QScreen>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    AppConfig config(AppConfig::resolvePath());
    ImageViewer viewer(config);

    // Restore the saved window geometry, clamped to the primary screen.
    const AppConfig::GeometryValues saved = config.windowGeometry(
        QPoint(viewer.x(), viewer.y()),
        QSize(WaffleConstants::DefaultWindowWidth, WaffleConstants::DefaultWindowHeight));
    const StartupGeometry startup = computeStartupGeometry(
        saved.x, saved.y, saved.w, saved.h, QApplication::primaryScreen()->availableGeometry());
    if (startup.maximized) {
        viewer.showMaximized();
    } else {
        viewer.setGeometry(startup.rect);
        viewer.show();
    }

    // Arguments are decoded with fromLocal8Bit, exactly as before (Q21).
    QStringList args;
    for (int i = 1; i < argc; ++i) {
        args << QString::fromLocal8Bit(argv[i]);
    }

    // An empty list means casual browsing mode (Q01).
    const QStringList startupImages = resolveStartupImages(args);
    if (startupImages.isEmpty()) {
        viewer.startCasualBrowsing();
    } else {
        viewer.showImages(startupImages);
    }

    return app.exec();
}
