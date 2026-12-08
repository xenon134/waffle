#pragma once

#include <QString>

class AppConfig;
class QMimeData;
class QWidget;

// Asks the user questions. The default implementation shows the real Qt
// dialogs; tests inject a fake instead.
class DialogProvider {
public:
    virtual ~DialogProvider() = default;

    // True when the user agrees to delete `fileName` permanently.
    virtual bool confirmPermanentDelete(const QString &fileName, QWidget *parent) = 0;

    // Chosen path for Save-As, empty when cancelled.
    virtual QString askSaveFile(const QString &suggestedPath, QWidget *parent) = 0;
};

class QtDialogProvider : public DialogProvider {
public:
    bool confirmPermanentDelete(const QString &fileName, QWidget *parent) override;
    QString askSaveFile(const QString &suggestedPath, QWidget *parent) override;
};

// Destination for saving `fileName` into `dir`: the name itself, or the first
// free "<base>_<n>.<suffix>" (Q13 naming: baseName() stops at the first dot).
QString uniqueDestination(const QString &dir, const QString &fileName);

// Clipboard payload for an image file: URL, native-path text and the decoded
// image when QImage can read it (Q14).
QMimeData *imageMimeData(const QString &filePath);

// The file/clipboard actions. Each returns the status text to show; an empty
// string means "leave the status alone".
class FileActions {
public:
    FileActions(AppConfig &config, DialogProvider *dialogs);

    // Swappable so tests can inject a fake.
    void setDialogProvider(DialogProvider *dialogs) { m_dialogs = dialogs; }

    QString download(const QString &sourcePath, bool saveAs, QWidget *parent);
    QString copyImage(const QString &filePath);
    QString editImage(const QString &filePath);
    QString openFileLocation(const QString &filePath);
    QString deleteImage(const QString &filePath, QWidget *parent);

private:
    AppConfig &m_config;
    DialogProvider *m_dialogs;
};
