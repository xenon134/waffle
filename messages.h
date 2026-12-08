#pragma once

#include <QString>

// Every user-visible message of the viewer, once. The text must stay
// byte-for-byte identical to the pre-refactor strings.
namespace Messages {

// Window titles
inline QString appTitle() { return QStringLiteral("Waffle"); }
inline QString imageTitle(const QString &name) { return QStringLiteral("%1 - Waffle").arg(name); }

// Loading
inline QString failedToOpenFile(const QString &name)
{
    return QStringLiteral("Failed to open file: ") + name;
}
inline QString failedToConvert(const QString &name)
{
    return QStringLiteral("Failed to convert %1 (check that ImageMagick is installed, or set magickPath in config.ini)")
        .arg(name);
}
inline QString failedToLoadImage(const QString &name)
{
    return QStringLiteral("Failed to load image: ") + name;
}

// Casual browsing
inline QString noCasualImagesFound() { return QStringLiteral("No casual images found."); }
inline QString historyReadErrorStartup() { return QStringLiteral("Error: Cannot open log file for reading."); }
inline QString historyCorruptStartup(const QString &detail)
{
    return QStringLiteral("Error: Log file is corrupted (%1).").arg(detail);
}
inline QString historyCorruptOnRead() { return QStringLiteral("Error: Log file corrupted on read."); }
inline QString historyCannotOpen() { return QStringLiteral("Error: Cannot open log file."); }
inline QString historyCannotCreateDirectory() { return QStringLiteral("Error: Failed to create log directory."); }
inline QString historyWriteFailed() { return QStringLiteral("Error: Failed to write to log file."); }
inline QString historyCannotSave() { return QStringLiteral("Error: Cannot open log file to save."); }

// Actions
inline QString downloadedTo(const QString &name) { return QStringLiteral("Downloaded to ") + name; }
inline QString downloadFailed() { return QStringLiteral("Download failed!"); }
inline QString copiedToClipboard() { return QStringLiteral("Copied to clipboard!"); }
inline QString reloaded() { return QStringLiteral("Reloaded!"); }
inline QString openedInEditor() { return QStringLiteral("Opened in editor"); }
inline QString fail(const QString &detail) { return QStringLiteral("Fail: ") + detail; }
inline QString deleted() { return QStringLiteral("Deleted!"); }
inline QString deleteCancelled() { return QStringLiteral("Delete cancelled"); }
inline QString couldNotDelete(const QString &name) { return QStringLiteral("Fail: could not delete ") + name; }
inline QString deleteImageTitle() { return QStringLiteral("Delete image"); }
inline QString trashUnavailablePermanentDelete(const QString &name)
{
    return QStringLiteral("The trash is not available for this location.\n\nDelete \"%1\" permanently?").arg(name);
}
inline QString saveImageTitle() { return QStringLiteral("Save Image"); }

} // namespace Messages
