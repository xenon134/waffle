#include "imageviewer.h"

#include "casualhistory.h"
#include "imageloader.h"

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(waffleCasualLog, "waffle.casual")

ImageViewer::ImageViewer(AppConfig &config) : config(config) {
    setWindowTitle("Waffle");
    resize(WaffleConstants::DefaultWindowWidth, WaffleConstants::DefaultWindowHeight);
    setStyleSheet(WaffleConstants::BackgroundStyle);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    canvas = new ImageCanvas;
    mainLayout->addWidget(canvas);

    bottomBar = new QWidget;
    bottomBar->setFixedHeight(WaffleConstants::BottomBarHeight);
    bottomBar->setStyleSheet(WaffleConstants::BottomBarStyle);
    auto *bottomLayout = new QHBoxLayout(bottomBar);
    bottomLayout->setContentsMargins(10, 0, 10, 0);

    // Left info zone (between left edge and buttons)
    infoLabelLeft = new QLabel;
    infoLabelLeft->setStyleSheet(WaffleConstants::InfoLeftStyle);
    infoLabelLeft->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    infoLabelLeft->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    infoLabelLeft->setMinimumWidth(0);
    bottomLayout->addWidget(infoLabelLeft, 1);

    // Center button zone
    auto *buttonContainer = new QWidget;
    auto *buttonLayout = new QHBoxLayout(buttonContainer);
    buttonLayout->setContentsMargins(0, 0, 0, 0);
    buttonLayout->setSpacing(10);

    auto *btnPrev = new QPushButton("\u2190"); // left arrow
    auto *btnNext = new QPushButton("\u2192"); // right arrow
    auto *btnFit = new QPushButton("\u26f6");
    auto *btnOne = new QPushButton("1:1");
    auto *btnCopy = new QPushButton("\u2398");
    auto *btnEdit = new QPushButton("\u270e"); // pencil icon
    auto *btnDelete = new QPushButton("X");
    
    btnPrev->setFocusPolicy(Qt::NoFocus);
    btnNext->setFocusPolicy(Qt::NoFocus);
    btnFit->setFocusPolicy(Qt::NoFocus);
    btnOne->setFocusPolicy(Qt::NoFocus);
    btnCopy->setFocusPolicy(Qt::NoFocus);
    btnEdit->setFocusPolicy(Qt::NoFocus);
    btnDelete->setFocusPolicy(Qt::NoFocus);
    
    const QString btnStyle = WaffleConstants::ButtonStyle;
    btnPrev->setStyleSheet(btnStyle);
    btnNext->setStyleSheet(btnStyle);
    btnFit->setStyleSheet(btnStyle);
    btnOne->setStyleSheet(btnStyle);
    btnCopy->setStyleSheet(btnStyle);
    btnEdit->setStyleSheet(btnStyle);
    btnDelete->setStyleSheet(btnStyle);

    buttonLayout->addWidget(btnPrev);
    buttonLayout->addWidget(btnFit);
    buttonLayout->addWidget(btnOne);
    buttonLayout->addWidget(btnCopy);
    buttonLayout->addWidget(btnEdit);
    buttonLayout->addWidget(btnDelete);
    buttonLayout->addWidget(btnNext);

    buttonContainer->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    bottomLayout->addWidget(buttonContainer, 0, Qt::AlignCenter);

    // Right info zone (between buttons and right edge)
    infoLabelRight = new QLabel;
    infoLabelRight->setStyleSheet(WaffleConstants::InfoRightStyle);
    infoLabelRight->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    infoLabelRight->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    infoLabelRight->setMinimumWidth(0);
    bottomLayout->addWidget(infoLabelRight, 1, Qt::AlignCenter);
    
    mainLayout->addWidget(bottomBar);

    connect(canvas, &ImageCanvas::zoomChanged, this, &ImageViewer::updateInfoDisplay);
    connect(canvas, &ImageCanvas::contextMenuRequested, this, &ImageViewer::showContextMenu);

    connect(btnPrev, &QPushButton::clicked, this, &ImageViewer::previousImage);
    connect(btnNext, &QPushButton::clicked, this, &ImageViewer::nextImage);
    connect(btnFit, &QPushButton::clicked, this, [this]() {
        setZoomState(ZoomModel::State::Fit);
    });
    connect(btnOne, &QPushButton::clicked, this, [this]() {
        setZoomState(ZoomModel::State::One);
    });
    connect(btnCopy, &QPushButton::clicked, this, &ImageViewer::copyImage);
    connect(btnEdit, &QPushButton::clicked, this, &ImageViewer::editImage);
    connect(btnDelete, &QPushButton::clicked, this, &ImageViewer::deleteImage);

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
        setStatus("Error: Cannot open log file for reading.");
    } else if (loaded.error == CasualHistory::LoadError::Corrupt) {
        setStatus(QString("Error: Log file is corrupted (%1).").arg(loaded.parseError));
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
        canvas->label()->setText("No casual images found.");
    }
}

void ImageViewer::loadImage(const QString &fileName) {
    const LoadResult result = ImageLoader::load(fileName, config);

    if (result.error.isEmpty()) {
        canvas->setPixmap(result.pixmap);
        // Use the original filename for UI metadata, but pixels come from the converted PNG when necessary
        setWindowTitle(QFileInfo(fileName).fileName() + " - Waffle");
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
        canvas->label()->setText(result.error);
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
    QString sourcePath = images[currentImageIndex];
    QString destPath;
    if (saveAs) {
        destPath = QFileDialog::getSaveFileName(this, "Save Image", sourcePath);
        if (destPath.isEmpty()) return;
    } else {
        const QString desktopPath = Platform::desktopDirectory();
        QFileInfo fi(sourcePath);
        destPath = QDir(desktopPath).filePath(fi.fileName());
        // If file exists, append number
        int counter = 1;
        QString baseName = fi.baseName();
        QString suffix = fi.suffix();
        while (QFile::exists(destPath)) {
            destPath = QDir(desktopPath).filePath(baseName + "_" + QString::number(counter) + "." + suffix);
            counter++;
        }
    }
    if (QFile::copy(sourcePath, destPath)) {
        setStatus("Downloaded to " + QFileInfo(destPath).fileName());
    } else {
        setStatus("Download failed!");
    }
}

void ImageViewer::copyImage() {
    if (!images.isEmpty()) {
        QString filePath = images[currentImageIndex];
        QMimeData *mimeData = new QMimeData;
        mimeData->setUrls({QUrl::fromLocalFile(filePath)});
        mimeData->setText(QDir::toNativeSeparators(filePath));
        
        QImage img(filePath);
        if (!img.isNull()) {
            mimeData->setImageData(img);
        }
        QApplication::clipboard()->setMimeData(mimeData);
        setStatus("Copied to clipboard!");
    }
}

void ImageViewer::reloadImage() {
    if (!images.isEmpty()) {
        loadImage(images[currentImageIndex]);
        setStatus("Reloaded!");
    }
}

void ImageViewer::editImage() {
    if (!images.isEmpty()) {
        const QString error = Platform::openInEditor(
            images[currentImageIndex], config.editorCommand());
        setStatus(error.isEmpty() ? "Opened in editor" : "Fail: " + error);
    }
}

void ImageViewer::openFileLocation() {
    if (!images.isEmpty()) {
        const QString error = Platform::revealInFileManager(images[currentImageIndex]);
        if (!error.isEmpty()) setStatus("Fail: " + error);
    }
}

void ImageViewer::deleteImage() {
    if (!images.isEmpty()) {
        const QString filePath = images[currentImageIndex];
        const Platform::DeleteOutcome outcome = Platform::deleteFile(
            filePath, config.deleteCommand());

        if (outcome.status == Platform::DeleteOutcome::Deleted) {
            setStatus("Deleted!");
        } else if (outcome.status == Platform::DeleteOutcome::TrashUnavailable) {
            // No trash on this filesystem (e.g. an NTFS/FUSE mount), so ask
            // before doing something irreversible.
            const auto answer = QMessageBox::warning(
                this, "Delete image",
                QString("The trash is not available for this location.\n\n"
                        "Delete \"%1\" permanently?").arg(QFileInfo(filePath).fileName()),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
            if (answer != QMessageBox::Yes) {
                setStatus("Delete cancelled");
            } else if (QFile::remove(filePath)) {
                setStatus("Deleted!");
            } else {
                setStatus("Fail: could not delete " + QFileInfo(filePath).fileName());
            }
        } else {
            setStatus("Fail: " + outcome.message);
        }
    }
}

void ImageViewer::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) updateFullscreenUi();
}

void ImageViewer::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Left) {
        previousImage();
    } else if (event->key() == Qt::Key_Right) {
        nextImage();
    } else if (event->key() == Qt::Key_Plus) {
        canvas->zoomAt(-1, QPoint()); // zoom out
    } else if (event->key() == Qt::Key_Minus) {
        canvas->zoomAt(1, QPoint()); // zoom in
    } else if (event->key() == Qt::Key_1) {
        setZoomState(ZoomModel::State::One);
    } else if (event->key() == Qt::Key_S) {
        if (event->modifiers() & Qt::ControlModifier) {
            download(true); // save as
        } else {
            download(false); // download to desktop
        }
    } else if (event->key() == Qt::Key_C) {
        copyImage();
    } else if (event->key() == Qt::Key_R) {
        reloadImage();
    } else if (event->key() == Qt::Key_E) {
        editImage();
    } else if (event->key() == Qt::Key_Delete) {
        deleteImage();
    } else {
        QWidget::keyPressEvent(event);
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
    infoLabelRight->setText(text);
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
        infoLabelLeft->clear();
        infoLabelRight->clear();
        return;
    }

    // Current image index / total images
    const QString indexStr = QString("%1/%2").arg(currentImageIndex + 1).arg(images.size());

    // One effective zoom for the zoom handler and the label (Q07).
    const double actualZoom = canvas->zoom().effectiveZoom(canvas->label()->pixmap().width(),
                                                          canvas->pixmap().width());
    const QString zoomStr = QString("%1x").arg(actualZoom, 0, 'f', 3);
    const QString resolutionStr = QString("%1 x %2").arg(canvas->pixmap().width()).arg(canvas->pixmap().height());

    infoLabelLeft->setText(QString("%1   %2   %3").arg(indexStr, zoomStr, resolutionStr));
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
