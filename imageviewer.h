#pragma once

#include <QApplication>
#include <QAction>
#include <QClipboard>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QResizeEvent>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidget>

#include <random>

#include "appconfig.h"
#include "imagecanvas.h"
#include "imagelist.h"
#include "platform.h"
#include "zoommodel.h"

// Named UI constants. Values are unchanged from the pre-refactor code.
namespace WaffleConstants {
inline constexpr int DefaultWindowWidth = 1043;
inline constexpr int DefaultWindowHeight = 600;
inline constexpr int BottomBarHeight = 50;
inline const QString BackgroundStyle = QStringLiteral("background-color: #eef3fa; color: black;");
inline const QString BottomBarStyle = QStringLiteral("background-color: #EEF3FA; color: white;");
inline const QString ButtonStyle = QStringLiteral("background-color: #fff; color: black; border: 1px solid #cccccc; padding: 5px 15px; border-radius: 3px;");
inline const QString InfoLeftStyle = QStringLiteral("font-family: 'Courier New', monospace; color: black; font-size: 18px;");
inline const QString InfoRightStyle = QStringLiteral("color: black; font-size: 18px;");
} // namespace WaffleConstants

class ImageViewer : public QWidget {
#ifdef WAFFLE_TESTING
    // Test-only accessor defined under tests/. A friend declaration is used
    // instead of #define private public because that macro changes MSVC name
    // mangling across translation units.
    friend struct ViewerTestAccess;
#endif
public:
    explicit ImageViewer(AppConfig &config);

    void showImages(const QStringList &fileNames);
    void startCasualBrowsing();

    void loadImage(const QString &fileName);

    void nextImage();

    void previousImage();

    void download(bool saveAs = false);

    void copyImage();

    void reloadImage();

    void editImage();

    void openFileLocation();

    void deleteImage();

protected:
    void changeEvent(QEvent *event) override;

    void keyPressEvent(QKeyEvent *event) override;

    void closeEvent(QCloseEvent *event) override;

    void showEvent(QShowEvent *event) override;

    void resizeEvent(QResizeEvent *event) override;

    void wheelEvent(QWheelEvent *event) override;

private:
    void setStatus(const QString &text);

    // Fullscreen mode: hide everything except the image. No panels, no
    // frames around it. Leaving fullscreen restores the bottom bar and the
    // usual border. Triggered by anything that changes the window state
    // (F11, OS/window-manager fullscreen, window menu, ...).
    void updateFullscreenUi();

    void setZoomState(ZoomModel::State state);

    void updateInfoDisplay();

    void showContextMenu(const QPoint &globalPos);

    ImageCanvas *canvas = nullptr;
    QWidget *bottomBar = nullptr;
    QLabel *infoLabelLeft = nullptr;
    QLabel *infoLabelRight = nullptr;
    QStringList images;
    int currentImageIndex = 0;
    AppConfig &config;

    bool isCasualMode = false;
    QString casualJsonPath;
};
