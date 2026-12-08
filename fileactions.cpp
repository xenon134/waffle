#include "fileactions.h"

#include "appconfig.h"
#include "messages.h"
#include "platform.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QMessageBox>
#include <QMimeData>
#include <QUrl>

bool QtDialogProvider::confirmPermanentDelete(const QString &fileName, QWidget *parent)
{
    const auto answer = QMessageBox::warning(
        parent, Messages::deleteImageTitle(), Messages::trashUnavailablePermanentDelete(fileName),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    return answer == QMessageBox::Yes;
}

QString QtDialogProvider::askSaveFile(const QString &suggestedPath, QWidget *parent)
{
    return QFileDialog::getSaveFileName(parent, Messages::saveImageTitle(), suggestedPath);
}

QString uniqueDestination(const QString &dir, const QString &fileName)
{
    QString destination = QDir(dir).filePath(fileName);
    const QFileInfo info(fileName);
    const QString baseName = info.baseName();
    const QString suffix = info.suffix();
    int counter = 1;
    while (QFile::exists(destination)) {
        destination = QDir(dir).filePath(baseName + "_" + QString::number(counter) + "." + suffix);
        counter++;
    }
    return destination;
}

QMimeData *imageMimeData(const QString &filePath)
{
    auto *mimeData = new QMimeData;
    mimeData->setUrls({QUrl::fromLocalFile(filePath)});
    mimeData->setText(QDir::toNativeSeparators(filePath));

    const QImage image(filePath);
    if (!image.isNull()) {
        mimeData->setImageData(image);
    }
    return mimeData;
}

FileActions::FileActions(AppConfig &config, DialogProvider *dialogs)
    : m_config(config), m_dialogs(dialogs)
{
}

QString FileActions::download(const QString &sourcePath, bool saveAs, QWidget *parent)
{
    QString destination;
    if (saveAs) {
        destination = m_dialogs->askSaveFile(sourcePath, parent);
        if (destination.isEmpty()) return QString();
    } else {
        destination = uniqueDestination(Platform::desktopDirectory(), QFileInfo(sourcePath).fileName());
    }

    if (QFile::copy(sourcePath, destination)) {
        return Messages::downloadedTo(QFileInfo(destination).fileName());
    }
    return Messages::downloadFailed();
}

QString FileActions::copyImage(const QString &filePath)
{
    QApplication::clipboard()->setMimeData(imageMimeData(filePath));
    return Messages::copiedToClipboard();
}

QString FileActions::editImage(const QString &filePath)
{
    const QString error = Platform::openInEditor(filePath, m_config.editorCommand());
    return error.isEmpty() ? Messages::openedInEditor() : Messages::fail(error);
}

QString FileActions::openFileLocation(const QString &filePath)
{
    const QString error = Platform::revealInFileManager(filePath);
    // Silent on success.
    return error.isEmpty() ? QString() : Messages::fail(error);
}

QString FileActions::deleteImage(const QString &filePath, QWidget *parent)
{
    const Platform::DeleteOutcome outcome = Platform::deleteFile(filePath, m_config.deleteCommand());

    switch (outcome.status) {
    case Platform::DeleteOutcome::Deleted:
        return Messages::deleted();
    case Platform::DeleteOutcome::TrashUnavailable: {
        // No trash on this filesystem: ask before doing something irreversible.
        const QString name = QFileInfo(filePath).fileName();
        if (!m_dialogs->confirmPermanentDelete(name, parent)) return Messages::deleteCancelled();
        if (QFile::remove(filePath)) return Messages::deleted();
        return Messages::couldNotDelete(name);
    }
    case Platform::DeleteOutcome::Error:
        break;
    }
    return Messages::fail(outcome.message);
}
