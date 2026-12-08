#pragma once

// Friend of ImageViewer (declared when WAFFLE_TESTING is defined), giving the
// tests access to otherwise-private members without #define private public.

#include "imageviewer.h"
#include "imagewidget.h"

#include <QLabel>
#include <QPixmap>
#include <QScrollArea>
#include <QWidget>

struct ViewerTestAccess {
    static QStringList images(const ImageViewer &v) { return v.images; }
    static int currentIndex(const ImageViewer &v) { return v.currentImageIndex; }
    static QString statusText(const ImageViewer &v) { return v.bottomBar->statusLabel()->text(); }
    static QString leftText(const ImageViewer &v) { return v.bottomBar->leftLabel()->text(); }
    static QString casualJsonPath(const ImageViewer &v) { return v.casualJsonPath; }
    static bool isCasualMode(const ImageViewer &v) { return v.isCasualMode; }
    static QPixmap originalPixmap(const ImageViewer &v) { return v.canvas->pixmap(); }
    static ImageWidget *imageWidget(const ImageViewer &v) { return v.canvas->imageWidget(); }
    static QLabel *leftLabel(const ImageViewer &v) { return v.bottomBar->leftLabel(); }
    static QLabel *rightLabel(const ImageViewer &v) { return v.bottomBar->statusLabel(); }
    static QScrollArea *scrollArea(const ImageViewer &v) { return v.canvas; }
    static BottomBar *bottomBar(const ImageViewer &v) { return v.bottomBar; }
    static ImageCanvas *canvas(const ImageViewer &v) { return v.canvas; }
    static ZoomModel::State zoomState(const ImageViewer &v) { return v.canvas->zoom().state(); }
    static double zoomLevel(const ImageViewer &v) { return v.canvas->zoom().level(); }

    static void setCurrentIndex(ImageViewer &v, int index) { v.currentImageIndex = index; }
    static void setZoomState(ImageViewer &v, ZoomModel::State state) { v.canvas->setZoomState(state); }
    static void reload(ImageViewer &v) { v.reloadImage(); }
    static void editImage(ImageViewer &v) { v.editImage(); }
    static void openFileLocation(ImageViewer &v) { v.openFileLocation(); }
    static void download(ImageViewer &v, bool saveAs) { v.download(saveAs); }
    static void copyImage(ImageViewer &v) { v.copyImage(); }
    static void deleteImage(ImageViewer &v) { v.deleteImage(); }
    static void zoomOffset(ImageViewer &v, int direction, QPoint pos) { v.canvas->zoomAt(direction, pos); }
    static void updateImage(ImageViewer &v) { v.canvas->updateImage(); }
    static void updateInfoDisplay(ImageViewer &v) { v.updateInfoDisplay(); }
    static void setDialogProvider(ImageViewer &v, DialogProvider *p) { v.fileActions.setDialogProvider(p); }
    static void loadImage(ImageViewer &v, const QString &file) { v.loadImage(file); }
};
