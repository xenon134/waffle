#include "imageviewer.h"
#include "imagelist.h"
#include "startup.h"

#include <QApplication>
#include <QScreen>
#include <QSettings>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    ImageViewer viewer;

    // Determine config file path
    const QString configPath = resolveConfigPath();

    viewer.setConfigPath(configPath);

    QSettings settings(configPath, QSettings::IniFormat);
    int x = settings.value("WindowPosX", viewer.x()).toInt();
    int y = settings.value("WindowPosY", viewer.y()).toInt();
    int w = settings.value("Width", WaffleConstants::DefaultWindowWidth).toInt();
    int h = settings.value("Height", WaffleConstants::DefaultWindowHeight).toInt();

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
    viewer.loadImages(resolveStartupImages(args));

    return app.exec();
}
