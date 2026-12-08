#include "imageviewer.h"
#include "imagelist.h"
#include "startup.h"

#include <QApplication>
#include <QScreen>
#include <QSettings>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    AppConfig config(AppConfig::resolvePath());
    ImageViewer viewer(config);

    const AppConfig::GeometryValues savedGeometry =
        config.windowGeometry(QPoint(viewer.x(), viewer.y()),
                              QSize(WaffleConstants::DefaultWindowWidth, WaffleConstants::DefaultWindowHeight));
    int x = savedGeometry.x;
    int y = savedGeometry.y;
    int w = savedGeometry.w;
    int h = savedGeometry.h;

    const StartupGeometry geometry = computeStartupGeometry(x, y, w, h, QApplication::primaryScreen()->availableGeometry());
    if (geometry.maximized) {
        viewer.showMaximized();
    } else {
        viewer.setGeometry(geometry.rect);
        viewer.show();
    }

    QStringList args;
    for (int i = 1; i < argc; ++i) {
        args << QString::fromLocal8Bit(argv[i]);
    }
    const QStringList startupImages = resolveStartupImages(args);
    if (startupImages.isEmpty()) {
        viewer.startCasualBrowsing();
    } else {
        viewer.showImages(startupImages);
    }

    return app.exec();
}
