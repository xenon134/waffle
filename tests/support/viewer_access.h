#pragma once

// Friend of ImageViewer (declared when WAFFLE_TESTING is defined), giving the
// tests access to otherwise-private members without #define private public.

#include "imageviewer.h"

#include <QLabel>
#include <QPixmap>
#include <QScrollArea>
#include <QWidget>

struct ViewerTestAccess {
    static QStringList images(const ImageViewer &v) { return v.images; }
    static int currentIndex(const ImageViewer &v) { return v.currentImageIndex; }
    static QString statusText(const ImageViewer &v) { return v.infoLabelRight->text(); }
    static QString leftText(const ImageViewer &v) { return v.infoLabelLeft->text(); }
    static QString casualJsonPath(const ImageViewer &v) { return v.casualJsonPath; }
    static bool isCasualMode(const ImageViewer &v) { return v.isCasualMode; }
    static QPixmap originalPixmap(const ImageViewer &v) { return v.originalPixmap; }
    static QLabel *imageLabel(const ImageViewer &v) { return v.imageLabel; }
    static QLabel *leftLabel(const ImageViewer &v) { return v.infoLabelLeft; }
    static QLabel *rightLabel(const ImageViewer &v) { return v.infoLabelRight; }
    static QScrollArea *scrollArea(const ImageViewer &v) { return v.scrollArea; }
    static QWidget *bottomBar(const ImageViewer &v) { return v.bottomBar; }
    static ImageViewer::ZoomState zoomState(const ImageViewer &v) { return v.zoomState; }
    static double zoomLevel(const ImageViewer &v) { return v.zoomLevel; }

    static void setCurrentIndex(ImageViewer &v, int index) { v.currentImageIndex = index; }
    static void loadImage(ImageViewer &v, const QString &file) { v.loadImage(file); }
    static void setZoomState(ImageViewer &v, ImageViewer::ZoomState state) { v.setZoomState(state); }
    static void reload(ImageViewer &v) { v.reloadImage(); }
    static void editImage(ImageViewer &v) { v.editImage(); }
    static void openFileLocation(ImageViewer &v) { v.openFileLocation(); }
    static void download(ImageViewer &v, bool saveAs) { v.download(saveAs); }
    static void copyImage(ImageViewer &v) { v.copyImage(); }
    static void deleteImage(ImageViewer &v) { v.deleteImage(); }
    static void zoomOffset(ImageViewer &v, int direction, QPoint pos) { v.zoomOffset(direction, pos); }
    static void updateImage(ImageViewer &v) { v.updateImage(); }
    static void updateInfoDisplay(ImageViewer &v) { v.updateInfoDisplay(); }
};
