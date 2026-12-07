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
    QString configPath;
    const char* envConfig = getenv("WaffleImager_config");
    if (envConfig) {
        configPath = QString::fromLocal8Bit(envConfig);
    } else {
        configPath = QCoreApplication::applicationDirPath() + "/config.ini";
    }

    viewer.setConfigPath(configPath);

    QSettings settings(configPath, QSettings::IniFormat);
    int x = settings.value("WindowPosX", viewer.x()).toInt();
    int y = settings.value("WindowPosY", viewer.y()).toInt();
    int w = settings.value("Width", 1043).toInt();
    int h = settings.value("Height", 600).toInt();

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

    viewer.show();

    return app.exec();
}
