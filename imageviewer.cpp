#include "imageviewer.h"

#include "casualhistory.h"
#include "imageloader.h"
#include "imagewidget.h"
#include "messages.h"

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(waffleCasualLog, "waffle.casual")

ImageViewer::ImageViewer(AppConfig &config) : config(config), fileActions(config, &defaultDialogs) {
    setWindowTitle(Messages::appTitle());
    resize(WaffleConstants::DefaultWindowWidth, WaffleConstants::DefaultWindowHeight);
    setStyleSheet(WaffleConstants::BackgroundStyle);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    canvas = new ImageCanvas;
    mainLayout->addWidget(canvas);

    // Button table: text, object name, handler - exactly this order.
    bottomBar = new BottomBar({
        {QString::fromUtf8("\u2190"), QStringLiteral("previousButton"), [this]() { previousImage(); }},
        {QString::fromUtf8("\u26f6"), QStringLiteral("fitButton"), [this]() { setZoomState(ZoomModel::State::Fit); }},
        {QStringLiteral("1:1"), QStringLiteral("oneButton"), [this]() { setZoomState(ZoomModel::State::One); }},
        {QString::fromUtf8("\U0001F512"), QStringLiteral("zoomLockButton"), {}},
        {QString::fromUtf8("\u2398"), QStringLiteral("copyButton"), [this]() { copyImage(); }},
        {QString::fromUtf8("\u270e"), QStringLiteral("editButton"), [this]() { editImage(); }},
        {QStringLiteral("X"), QStringLiteral("deleteButton"), [this]() { deleteImage(); }},
        {QString::fromUtf8("\u2192"), QStringLiteral("nextButton"), [this]() { nextImage(); }},
        {QString::fromUtf8("\u2922"), QStringLiteral("fullscreenButton"), [this]() { toggleFullScreen(); }},
    });
    mainLayout->addWidget(bottomBar);

    connect(canvas, &ImageCanvas::zoomChanged, this, &ImageViewer::updateInfoDisplay);
    connect(canvas, &ImageCanvas::contextMenuRequested, this, &ImageViewer::showContextMenu);

    // Zoom lock: wheel scrolling switches between zooming and panning.
    QPushButton *zoomLockButton = nullptr;
    QPushButton *fullscreenButton = nullptr;
    for (QPushButton *button : bottomBar->buttons()) {
        if (button->objectName() == QLatin1String("zoomLockButton")) zoomLockButton = button;
        if (button->objectName() == QLatin1String("fullscreenButton")) fullscreenButton = button;
    }
    if (zoomLockButton) {
        zoomLockButton->setCheckable(true);
        zoomLockButton->setChecked(canvas->isZoomLocked());
        zoomLockButton->setText(QString::fromUtf8(canvas->isZoomLocked() ? "\U0001F513" : "\U0001F512"));
        zoomLockButton->setToolTip(canvas->isZoomLocked()
            ? QStringLiteral("Zoom lock on: scrolling pans; click for scrolling to zoom")
            : QStringLiteral("Zoom lock off: scrolling zooms; click for scrolling to pan"));
        connect(zoomLockButton, &QPushButton::toggled, this, [this, zoomLockButton](bool locked) {
            canvas->setZoomLocked(locked);
            zoomLockButton->setText(QString::fromUtf8(locked ? "\U0001F513" : "\U0001F512"));
            zoomLockButton->setToolTip(locked
                ? QStringLiteral("Zoom lock on: scrolling pans; click for scrolling to zoom")
                : QStringLiteral("Zoom lock off: scrolling zooms; click for scrolling to pan"));
        });
    }
    if (fullscreenButton) fullscreenButton->setToolTip(QStringLiteral("Toggle fullscreen (F11)"));

}

void ImageViewer::showImages(const QStringList &fileNames)
{
    isCasualMode = false;
    images = fileNames;
    currentImageIndex = 0;
    if (!images.isEmpty()) {
        loadImage(images[currentImageIndex]);
    }
}

void ImageViewer::startCasualBrowsing()
{
    isCasualMode = true;

    qCDebug(waffleCasualLog) << "Starting casual browsing";

    casualJsonPath = Platform::casualHistoryPath();
    qCDebug(waffleCasualLog) << "History file:" << casualJsonPath;

    QStringList foundFiles;
    const QStringList dirs = config.casualDirectories();
    qCDebug(waffleCasualLog) << "Scanning" << dirs.size() << "directories";
    for (const QString &d : dirs) {
        foundFiles << listImageFiles(d);
    }
    qCDebug(waffleCasualLog) << "Found" << foundFiles.size() << "files";

    const CasualHistory history(casualJsonPath);
    const CasualHistory::LoadResult loaded = history.load();
    if (loaded.error == CasualHistory::LoadError::CannotOpen) {
        setStatus(Messages::historyReadErrorStartup());
    } else if (loaded.error == CasualHistory::LoadError::Corrupt) {
        setStatus(Messages::historyCorruptStartup(loaded.parseError));
    }
    qCDebug(waffleCasualLog) << "History entries:" << loaded.counts.size();

    std::random_device rd;
    std::mt19937 rng(rd());
    const BrowsingOrder order = orderForBrowsing(foundFiles, loaded.counts, rng);
    qCDebug(waffleCasualLog) << "Bin stats:" << order.stats;

    if (!order.stats.isEmpty()) {
        setStatus(order.stats);
    }

    images = order.files;
    currentImageIndex = 0;
    if (!images.isEmpty()) {
        loadImage(images[currentImageIndex]);
    } else {
        canvas->imageWidget()->setMessage(Messages::noCasualImagesFound());
    }
}

void ImageViewer::loadImage(const QString &fileName) {
    const LoadResult result = ImageLoader::load(fileName, config);

    if (result.error.isEmpty()) {
        canvas->setPixmap(result.pixmap);
        // Use the original filename for UI metadata, but pixels come from the converted PNG when necessary
        setWindowTitle(Messages::imageTitle(QFileInfo(fileName).fileName()));
        setZoomState(ZoomModel::State::Fit);

        if (isCasualMode) {
            const QString status = CasualHistory(casualJsonPath).increment(fileName);
            if (!status.isEmpty()) setStatus(status);
        }
    } else {
        // Q09: an open/convert failure leaves the previous pixmap untouched,
        // a decode failure nulls it exactly like QPixmap::load did.
        if (result.status == LoadResult::Status::DecodeFailed) {
            canvas->setPixmap(result.pixmap);
        }
        canvas->imageWidget()->setMessage(result.error);
    }
}

void ImageViewer::nextImage() {
    if (images.size() <= 1) return;
    currentImageIndex = (currentImageIndex + 1) % images.size();
    loadImage(images[currentImageIndex]);
}

void ImageViewer::previousImage() {
    if (images.size() <= 1) return;
    currentImageIndex = (currentImageIndex - 1 + images.size()) % images.size();
    loadImage(images[currentImageIndex]);
}

void ImageViewer::download(bool saveAs) {
    if (images.isEmpty()) return;
    const QString status = fileActions.download(images[currentImageIndex], saveAs, this);
    if (!status.isEmpty()) setStatus(status);
}

void ImageViewer::copyImage() {
    if (images.isEmpty()) return;
    setStatus(fileActions.copyImage(images[currentImageIndex]));
}

void ImageViewer::reloadImage() {
    if (images.isEmpty()) return;
    loadImage(images[currentImageIndex]);
    // Q15: shown even when the reload failed.
    setStatus(Messages::reloaded());
}

void ImageViewer::editImage() {
    if (images.isEmpty()) return;
    setStatus(fileActions.editImage(images[currentImageIndex]));
}

void ImageViewer::openFileLocation() {
    if (images.isEmpty()) return;
    const QString status = fileActions.openFileLocation(images[currentImageIndex]);
    if (!status.isEmpty()) setStatus(status);
}

void ImageViewer::deleteImage() {
    if (images.isEmpty()) return;
    setStatus(fileActions.deleteImage(images[currentImageIndex], this));
}

void ImageViewer::toggleFullScreen()
{
    if (isFullScreen()) showNormal();
    else showFullScreen();
}

void ImageViewer::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) updateFullscreenUi();
}

void ImageViewer::keyPressEvent(QKeyEvent *event) {
    switch (event->key()) {
    case Qt::Key_Left: previousImage(); break;
    case Qt::Key_Right: nextImage(); break;
    // Q04: inverted - '+' zooms out, '-' zooms in, anchored top-left.
    case Qt::Key_Plus: canvas->zoomAt(-1, QPoint()); break;
    case Qt::Key_Minus: canvas->zoomAt(1, QPoint()); break;
    case Qt::Key_1: setZoomState(ZoomModel::State::One); break;
    // Modifiers do not block the shortcut: Ctrl+S saves as, Ctrl+C copies.
    case Qt::Key_S: download(event->modifiers() & Qt::ControlModifier); break;
    case Qt::Key_C: copyImage(); break;
    case Qt::Key_R: reloadImage(); break;
    case Qt::Key_E: editImage(); break;
    case Qt::Key_Delete: deleteImage(); break;
    default: QWidget::keyPressEvent(event); break;
    }
}

void ImageViewer::closeEvent(QCloseEvent *event) {
    if (isMaximized()) {
        config.saveMaximizedGeometry();
    } else {
        config.saveWindowGeometry(QRect(x(), y(), width(), height()));
    }
    config.sync();
    QWidget::closeEvent(event);
}

void ImageViewer::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    // Force an update once the layout and viewport have their final initial sizes calculated
    QTimer::singleShot(0, this, [this]() {
        if (canvas->zoom().state() == ZoomModel::State::Fit) {
            canvas->updateImage();
        }
    });
}

void ImageViewer::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (canvas->zoom().state() == ZoomModel::State::Fit) {
        canvas->updateImage();
    }
}

void ImageViewer::wheelEvent(QWheelEvent *event) {
    // Position is passed through unchanged (viewer coordinates) - Q05/Q06.
    canvas->zoomAt(event->angleDelta().y(), event->position().toPoint());
}

void ImageViewer::setStatus(const QString &text) {
    bottomBar->setStatus(text);
}

void ImageViewer::updateFullscreenUi() {
    const bool fullscreen = isFullScreen();
    if (bottomBar) bottomBar->setVisible(!fullscreen);
    if (canvas) canvas->setFrameShape(fullscreen ? QFrame::NoFrame : QFrame::StyledPanel);
    if (canvas && canvas->zoom().state() == ZoomModel::State::Fit) canvas->updateImage();
}

void ImageViewer::setZoomState(ZoomModel::State state) {
    canvas->setZoomState(state);
}

void ImageViewer::updateInfoDisplay() {
    if (canvas->pixmap().isNull()) {
        bottomBar->setLeftText(QString());
        bottomBar->setStatus(QString());
        return;
    }

    // Current image index / total images
    const QString indexStr = QString("%1/%2").arg(currentImageIndex + 1).arg(images.size());

    // One effective zoom for the zoom handler and the label (Q07).
    const double actualZoom = canvas->zoom().effectiveZoom(canvas->imageWidget()->displayedSize().width(),
                                                          canvas->pixmap().width());
    const QString zoomStr = QString("%1x").arg(actualZoom, 0, 'f', 3);
    const QString resolutionStr = QString("%1 x %2").arg(canvas->pixmap().width()).arg(canvas->pixmap().height());

    bottomBar->setLeftText(QString("%1   %2   %3").arg(indexStr, zoomStr, resolutionStr));
}

void ImageViewer::showContextMenu(const QPoint &globalPos) {
    QMenu menu(this);
    menu.setStyleSheet("QMenu { border: 1px solid #ccc; } QMenu::item { padding: 5px 25px 5px 20px; } QMenu::item:selected { background-color: #e0e0e0; color: black; }");
    QAction *openLocationAction = menu.addAction("Open file location");
    QAction *reloadAction = menu.addAction("Reload");

    QAction *selectedAction = menu.exec(globalPos);
    if (selectedAction == openLocationAction) {
        openFileLocation();
    } else if (selectedAction == reloadAction) {
        reloadImage();
    }
}
