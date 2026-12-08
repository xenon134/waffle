#include "imageviewer.h"

void ImageViewer::setConfigPath(const QString& path) {
    configFile = new QSettings(path, QSettings::IniFormat, this);
}

QString ImageViewer::configValue(const QString &key, const QString &defaultValue) const {
    const QString value = configFile ? configFile->value(key).toString().trimmed() : QString();
    return value.isEmpty() ? defaultValue : value;
}

QStringList ImageViewer::configPathList(const QString &key, const QStringList &defaults) const {
    const QString raw = configValue(key, QString());
    if (raw.isEmpty()) return defaults;
    QStringList paths;
    const QStringList parts = raw.split(';', Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const QString path = part.trimmed();
        if (!path.isEmpty()) paths << QDir::fromNativeSeparators(path);
    }
    return paths.isEmpty() ? defaults : paths;
}

ImageViewer::ImageViewer() {
    setWindowTitle("Waffle");
    resize(WaffleConstants::DefaultWindowWidth, WaffleConstants::DefaultWindowHeight);
    setStyleSheet(WaffleConstants::BackgroundStyle);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    imageLabel = new QLabel;
    imageLabel->setAlignment(Qt::AlignCenter);

    scrollArea = new QScrollArea;
    scrollArea->setWidget(imageLabel);
    scrollArea->setAlignment(Qt::AlignCenter);
    scrollArea->setWidgetResizable(false);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->viewport()->installEventFilter(this);
    mainLayout->addWidget(scrollArea);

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
    scrollArea->setFocusPolicy(Qt::NoFocus);
    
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

    connect(btnPrev, &QPushButton::clicked, this, &ImageViewer::previousImage);
    connect(btnNext, &QPushButton::clicked, this, &ImageViewer::nextImage);
    connect(btnFit, &QPushButton::clicked, this, [this]() {
        setZoomState(ZoomState::Fit);
    });
    connect(btnOne, &QPushButton::clicked, this, [this]() {
        setZoomState(ZoomState::One);
    });
    connect(btnCopy, &QPushButton::clicked, this, &ImageViewer::copyImage);
    connect(btnEdit, &QPushButton::clicked, this, &ImageViewer::editImage);
    connect(btnDelete, &QPushButton::clicked, this, &ImageViewer::deleteImage);

}

void ImageViewer::loadImages(const QStringList &fileNames) {
    if (fileNames.isEmpty()) {
        isCasualMode = true;
        
        const bool DEBUG = false; // Set to true to enable logging
        const QString desktopPath = Platform::desktopDirectory();
        QFile debugFile(QDir(desktopPath).filePath("log.txt"));
        QString dummyString;
        QTextStream debugStream(&dummyString);
        
        if (DEBUG) {
            debugFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
            debugStream.setDevice(&debugFile);
        }
        debugStream << "\n--- Starting Casual Mode Load ---\n";

        QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        // In Windows this might append organizationName/appName. 
        // Fallback to explicit APPDATA if preferred, but APPDATA is typically what is meant.
        QString rawAppData = qEnvironmentVariable("APPDATA");
        if (!rawAppData.isEmpty()) {
            casualJsonPath = QDir(rawAppData).filePath("imager/casual_browsing_mode_images.json");
        } else {
            casualJsonPath = QDir(appData).filePath("imager/casual_browsing_mode_images.json");
        }
        debugStream << "JSON Path: " << casualJsonPath << "\n";
        
        // Scan for files
        QStringList foundFiles;
        const QStringList dirs = configPathList("casualDirectories", Platform::defaultCasualDirectories());
        debugStream << "Scanning " << dirs.size() << " directories.\n";
        for (const QString &d : dirs) {
            foundFiles << listImageFiles(d);
        }
        debugStream << "Found " << foundFiles.size() << " files in directories.\n";

        // Read json
        std::map<QString, int> viewCounts;
        QFile jsonFile(casualJsonPath);
        if (jsonFile.exists()) {
            debugStream << "JSON file exists.\n";
            if (!jsonFile.open(QIODevice::ReadOnly)) {
                setStatus("Error: Cannot open log file for reading.");
                debugStream << "Error: Cannot open JSON file for reading.\n";
            } else {
                QJsonParseError parseError;
                QByteArray fileData = jsonFile.readAll();
                QJsonDocument doc = QJsonDocument::fromJson(fileData, &parseError);
                if (parseError.error != QJsonParseError::NoError) {
                    setStatus(QString("Error: Log file is corrupted (%1).").arg(parseError.errorString()));
                    debugStream << "JSON Parse Error: " << parseError.errorString() << "\n";
                    debugStream << "Raw JSON starts with: " << fileData.left(50) << "\n";
                } else {
                    QJsonObject obj = doc.object();
                    debugStream << "JSON Object contains " << obj.keys().size() << " keys.\n";
                    for (auto it = obj.begin(); it != obj.end(); ++it) {
                        QString nativeKey = QDir::toNativeSeparators(it.key());
                        viewCounts[nativeKey] = it.value().toInt();
                    }
                    if (!viewCounts.empty()) {
                        debugStream << "Sample mapped view counts (up to 3):\n";
                        int i = 0;
                        for (auto it = viewCounts.begin(); it != viewCounts.end() && i < 3; ++it, ++i) {
                            debugStream << "  " << it->first << " -> " << it->second << "\n";
                        }
                    }
                }
                jsonFile.close();
            }
        } else {
            debugStream << "JSON file DOES NOT exist.\n";
        }

        // Group by count
        std::map<int, QVector<QString>> bins;
        int matchCount = 0;
        for (const QString &f : foundFiles) {
            QString nativeF = QDir::toNativeSeparators(f);
            int count = viewCounts.count(nativeF) ? viewCounts[nativeF] : 0;
            if (count > 0) matchCount++;
            if (viewCounts.count(f) && !viewCounts.count(nativeF)) {
                debugStream << "WARNING: File matched un-native path! " << f << "\n";
            }
            bins[count].push_back(f);
        }
        debugStream << "Files with count > 0: " << matchCount << "\n";

        // Shuffle each bin and combine
        QStringList sortedFiles;
        QStringList debugStats;
        std::random_device rd;
        std::mt19937 g(rd());
        for (auto &pair : bins) {
            int count = pair.first;
            QVector<QString> &binFiles = pair.second;
            debugStats << QString("%1x%2").arg(count).arg(binFiles.size());
            debugStream << "Bin " << count << " has " << binFiles.size() << " files.\n";
            std::shuffle(binFiles.begin(), binFiles.end(), g);
            for (const QString &f : binFiles) {
                sortedFiles << f;
            }
        }
        debugStream.flush();
        debugFile.close();

        if (!debugStats.isEmpty()) {
            setStatus(debugStats.join(" "));
        }

        images = sortedFiles;
        currentImageIndex = 0;
        if (!images.isEmpty()) {
            loadImage(images[currentImageIndex]);
        } else {
            imageLabel->setText("No casual images found.");
        }

    } else {
        isCasualMode = false;
        images = fileNames;
        currentImageIndex = 0;
        if (!images.isEmpty()) {
            loadImage(images[currentImageIndex]);
        } else {
            imageLabel->setText("No images provided.");
        }
    }
}

void ImageViewer::loadImage(const QString &fileName) {
    QFileInfo fi(fileName);

    // Determine whether the file needs proxy conversion via ImageMagick
    QString ext = fi.suffix().toLower();
    static const QSet<QString> proxyExts = { "heic", "heif", "avif", "jp2", "j2k", "jpx" };

    QString targetLoadPath = fileName;
    if (proxyExts.contains(ext)) {
        QFile file(fileName);
        if (!file.open(QIODevice::ReadOnly)) {
            imageLabel->setText("Failed to open file: " + fi.fileName());
            return;
        }

        QCryptographicHash hash(QCryptographicHash::Md5);
        while (!file.atEnd()) {
            QByteArray chunk = file.read(WaffleConstants::HashChunkSize);
            hash.addData(chunk);
        }
        QString hex = hash.result().toHex();

        QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        QDir().mkpath(tempDir);
        QString tempPath = QDir(tempDir).filePath(hex + ".png");

        if (!QFileInfo::exists(tempPath) && configFile) {
            const QString magickPath = configValue("magickPath", Platform::defaultMagickPath());
            int rc = QProcess::execute(magickPath, QStringList() << fileName << tempPath);
            if (rc != 0) {
                imageLabel->setText(QString("Failed to convert %1 (check that ImageMagick is installed, or set magickPath in config.ini)").arg(fi.fileName()));
                return;
            }
        }

        targetLoadPath = tempPath;
    }

    if (originalPixmap.load(targetLoadPath)) {
        // Use the original filename for UI metadata, but pixels come from the converted PNG when necessary
        setWindowTitle(fi.fileName() + " - Waffle");
        setZoomState(ZoomState::Fit);

        if (isCasualMode) {
            QString nativePath = QDir::toNativeSeparators(fileName);
            QFile jsonFile(casualJsonPath);
            QJsonObject rootObj;
            if (jsonFile.exists()) {
                if (jsonFile.open(QIODevice::ReadOnly)) {
                    QJsonParseError parseError;
                    QJsonDocument doc = QJsonDocument::fromJson(jsonFile.readAll(), &parseError);
                    if (parseError.error != QJsonParseError::NoError) {
                        setStatus("Error: Log file corrupted on read.");
                    } else {
                        rootObj = doc.object();
                    }
                    jsonFile.close();
                } else {
                    setStatus("Error: Cannot open log file.");
                }
            }

            int currentCount = rootObj[nativePath].toInt(0);
            rootObj[nativePath] = currentCount + 1;

            if (!QDir().mkpath(QFileInfo(casualJsonPath).absolutePath())) {
                setStatus("Error: Failed to create log directory.");
            } else if (jsonFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                QJsonDocument resultDoc(rootObj);
                if (jsonFile.write(resultDoc.toJson(QJsonDocument::Indented)) == -1) {
                     setStatus("Error: Failed to write to log file.");
                }
                jsonFile.close();
            } else {
                setStatus("Error: Cannot open log file to save.");
            }
        }
    } else {
        imageLabel->setText("Failed to load image: " + fi.fileName());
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
            images[currentImageIndex],
            configValue("editorCommand", Platform::defaultEditorCommand()));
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
    if (!images.isEmpty() && configFile) {
        const QString filePath = images[currentImageIndex];
        const Platform::DeleteOutcome outcome = Platform::deleteFile(
            filePath,
            configValue("deleteCommand", Platform::defaultDeleteCommand()));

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
        zoomOffset(-1, QPoint()); // zoom out
    } else if (event->key() == Qt::Key_Minus) {
        zoomOffset(1, QPoint()); // zoom in
    } else if (event->key() == Qt::Key_1) {
        setZoomState(ZoomState::One);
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
    if (configFile) {
        if (isMaximized()) {
            configFile->setValue("WindowPosX", -1);
            configFile->setValue("WindowPosY", -1);
            configFile->setValue("Width", -1);
            configFile->setValue("Height", -1);
        } else {
            configFile->setValue("WindowPosX", x());
            configFile->setValue("WindowPosY", y());
            configFile->setValue("Width", width());
            configFile->setValue("Height", height());
        }
        configFile->sync();
    }
    QWidget::closeEvent(event);
}

void ImageViewer::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    // Force an update once the layout and viewport have their final initial sizes calculated
    QTimer::singleShot(0, this, [this]() {
        if (zoomState == ZoomState::Fit) {
            updateImage();
        }
    });
}

bool ImageViewer::eventFilter(QObject *obj, QEvent *event) {
    if (obj == scrollArea->viewport()) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *mouseEv = static_cast<QMouseEvent*>(event);
            if (mouseEv->button() == Qt::LeftButton) {
                isPanning = true;
                lastMousePos = mouseEv->pos();
                scrollArea->setCursor(Qt::ClosedHandCursor);
                return true;
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto *mouseEv = static_cast<QMouseEvent*>(event);
            if (isPanning) {
                QPoint delta = mouseEv->pos() - lastMousePos;
                lastMousePos = mouseEv->pos();
                scrollArea->horizontalScrollBar()->setValue(scrollArea->horizontalScrollBar()->value() - delta.x());
                scrollArea->verticalScrollBar()->setValue(scrollArea->verticalScrollBar()->value() - delta.y());
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto *mouseEv = static_cast<QMouseEvent*>(event);
            if (mouseEv->button() == Qt::LeftButton) {
                isPanning = false;
                scrollArea->setCursor(Qt::ArrowCursor);
                return true;
            }
        } else if (event->type() == QEvent::Wheel) {
            auto *wheelEv = static_cast<QWheelEvent*>(event);
            // forward to our wheelEvent so we can use viewport-relative coords
            this->wheelEvent(wheelEv);
            return true;
        } else if (event->type() == QEvent::ContextMenu) {
            QMenu menu(this);
            menu.setStyleSheet("QMenu { border: 1px solid #ccc; } QMenu::item { padding: 5px 25px 5px 20px; } QMenu::item:selected { background-color: #e0e0e0; color: black; }");
            QAction *openLocationAction = menu.addAction("Open file location");
            QAction *reloadAction = menu.addAction("Reload");
            
            QAction *selectedAction = menu.exec(QCursor::pos());
            if (selectedAction == openLocationAction) {
                openFileLocation();
            } else if (selectedAction == reloadAction) {
                reloadImage();
            }
            return true;
        }
    }
    return QWidget::eventFilter(obj, event);
}

void ImageViewer::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (zoomState == ZoomState::Fit) {
        updateImage();
    }
}

void ImageViewer::wheelEvent(QWheelEvent *event) {
    // Mouse position relative to the scrollArea viewport
    QPoint mousePos = event->position().toPoint();
    zoomOffset(event->angleDelta().y(), mousePos);
}

void ImageViewer::setStatus(const QString &text) {
    infoLabelRight->setText(text);
}

void ImageViewer::updateFullscreenUi() {
    const bool fullscreen = isFullScreen();
    if (bottomBar) bottomBar->setVisible(!fullscreen);
    if (scrollArea) scrollArea->setFrameShape(fullscreen ? QFrame::NoFrame : QFrame::StyledPanel);
    if (zoomState == ZoomState::Fit) updateImage();
}

void ImageViewer::zoomOffset(int direction, QPoint mousePos) {
    if (originalPixmap.isNull()) return;
    // 1. Determine old zoom
    double oldZoom;
    if (zoomState == ZoomState::Fit) {
        oldZoom = (double)imageLabel->pixmap().width() / originalPixmap.width();
    } else if (zoomState == ZoomState::One) {
        oldZoom = 1.0;
    } else {
        oldZoom = zoomLevel;
    }

    // 2. Capture current scrollbar positions
    QPoint oldScroll(scrollArea->horizontalScrollBar()->value(), scrollArea->verticalScrollBar()->value());

    // 3. Compute image coordinate under the mouse (in original pixmap space)
    QPointF imagePos = QPointF(mousePos + oldScroll) / oldZoom;

    // 4. Compute new zoom level
    if (direction > 0) {
        zoomLevel = oldZoom * WaffleConstants::ZoomStep;
    } else if (direction < 0) {
        zoomLevel = oldZoom / WaffleConstants::ZoomStep;

        // you cannot reduce an image smaller than a single indivisble pixel
        double minZoom = 1.0 / std::min(originalPixmap.width(), originalPixmap.height());
        if (zoomLevel < minZoom) zoomLevel = minZoom;
    } else { return; }

    zoomState = ZoomState::Custom;

    // 5. Apply the new scale first so scroll ranges update
    updateImage();

    // 6. Compute new content position for the same image point and set scrollbars
    QPointF newContentPos = imagePos * zoomLevel;
    scrollArea->horizontalScrollBar()->setValue(static_cast<int>(newContentPos.x() - mousePos.x()));
    scrollArea->verticalScrollBar()->setValue(static_cast<int>(newContentPos.y() - mousePos.y()));
}

void ImageViewer::setZoomState(ZoomState state) {
    zoomState = state;
    if (state == ZoomState::One) {
        zoomLevel = 1.0;
    }
    updateImage();
}

void ImageViewer::updateImage() {
    if (originalPixmap.isNull()) return;

    QPixmap scaledPixmap;
    if (zoomState == ZoomState::Fit) {
        QSize viewportSize = scrollArea->viewport()->size();

        // Calculate the effective zoom ratio for Fit mode
        double ratioW = (double)viewportSize.width() / originalPixmap.width();
        double ratioH = (double)viewportSize.height() / originalPixmap.height();
        double effectiveZoom = std::min(ratioW, ratioH);

        scaledPixmap = originalPixmap.scaled(viewportSize, Qt::KeepAspectRatio,
            effectiveZoom > WaffleConstants::FastTransformZoom ? Qt::FastTransformation : Qt::SmoothTransformation);
    } else if (zoomState == ZoomState::One) {
        scaledPixmap = originalPixmap;
    } else {
        QSize newSize = originalPixmap.size() * zoomLevel;
        if (newSize.width() < 1) newSize.setWidth(1);
        if (newSize.height() < 1) newSize.setHeight(1);
        scaledPixmap = originalPixmap.scaled(newSize, Qt::KeepAspectRatio,
            zoomLevel > WaffleConstants::FastTransformZoom ? (Qt::FastTransformation): (Qt::SmoothTransformation));
    }

    // Handle RGBA images by adding a white background
    if (scaledPixmap.hasAlpha()) {
        QPixmap background(scaledPixmap.size());
        background.fill(Qt::white);
        QPainter painter(&background);
        painter.drawPixmap(0, 0, scaledPixmap);
        painter.end();
        scaledPixmap = background;
    }

    imageLabel->setPixmap(scaledPixmap);
    imageLabel->resize(scaledPixmap.size());

    updateInfoDisplay();
}

void ImageViewer::updateInfoDisplay() {
    if (originalPixmap.isNull()) {
        infoLabelLeft->clear();
        infoLabelRight->clear();
        return;
    }

    // Current image index / total images
    QString indexStr = QString("%1/%2").arg(currentImageIndex + 1).arg(images.size());

    // Zoom level calculation
    double actualZoom;
    if (zoomState == ZoomState::Fit) {
        actualZoom = (double)imageLabel->pixmap().width() / originalPixmap.width();
    } else if (zoomState == ZoomState::One) {
        actualZoom = 1.0;
    } else {
        actualZoom = zoomLevel;
    }

    QString zoomStr = QString("%1x").arg(actualZoom, 0, 'f', 3);
    QString resolutionStr = QString("%1 x %2").arg(originalPixmap.width()).arg(originalPixmap.height());

    infoLabelLeft->setText(QString("%1   %2   %3").arg(indexStr, zoomStr, resolutionStr));
}
