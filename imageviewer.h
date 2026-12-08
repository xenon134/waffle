#pragma once

#include <QApplication>
#include <QAction>
#include <QClipboard>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QCursor>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidget>

#include <QVector>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTextStream>
#include <map>
#include <algorithm>
#include <random>
#include "platform.h"
#include "imagelist.h"

// Named UI constants. Values are unchanged from the pre-refactor code.
namespace WaffleConstants {
inline constexpr int DefaultWindowWidth = 1043;
inline constexpr int DefaultWindowHeight = 600;
inline constexpr int BottomBarHeight = 50;
inline constexpr double ZoomStep = 1.08383;
inline constexpr double FastTransformZoom = 4.0;
inline constexpr int HashChunkSize = 8192;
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
    void setConfigPath(const QString& path);

    // Reads a config key, falling back to `defaultValue` when the key is
    // missing or deliberately left empty (empty means "use platform default").
    QString configValue(const QString &key, const QString &defaultValue) const;

    // Reads a semicolon-separated list of directories from the config, falling
    // back to `defaults` when the key is empty.
    QStringList configPathList(const QString &key, const QStringList &defaults) const;

    enum class ZoomState { Fit, One, Custom };

    ImageViewer();

    void loadImages(const QStringList &fileNames);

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

    bool eventFilter(QObject *obj, QEvent *event) override;

    void resizeEvent(QResizeEvent *event) override;

    void wheelEvent(QWheelEvent *event) override;

private:
    void setStatus(const QString &text);

    // Fullscreen mode: hide everything except the image. No panels, no
    // frames around it. Leaving fullscreen restores the bottom bar and the
    // usual border. Triggered by anything that changes the window state
    // (F11, OS/window-manager fullscreen, window menu, ...).
    void updateFullscreenUi();

    void zoomOffset(int direction, QPoint mousePos);

    void setZoomState(ZoomState state);

    void updateImage();

    void updateInfoDisplay();

    QLabel *imageLabel = nullptr;
    QScrollArea *scrollArea = nullptr;
    QWidget *bottomBar = nullptr;
    QLabel *infoLabelLeft = nullptr;
    QLabel *infoLabelRight = nullptr;
    QPixmap originalPixmap;
    ZoomState zoomState = ZoomState::Fit;
    double zoomLevel = 1.0;
    QStringList images;
    int currentImageIndex = 0;
    QPoint lastMousePos;
    bool isPanning = false;
    QSettings* configFile = nullptr;
    
    bool isCasualMode = false;
    QString casualJsonPath;
};
