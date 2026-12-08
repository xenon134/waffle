#include "platform.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>
namespace {

constexpr int ProcessStartTimeoutMs = 10000;
constexpr int ProcessFinishTimeoutMs = 30000;
constexpr int ProcessKillWaitMs = 1000;
constexpr int FileManagerTimeoutMs = 5000;

bool isSet(const QString &value) { return !value.trimmed().isEmpty(); }

// Outcome of one blocking child process.
struct ProcessResult {
    enum class Kind { Ok, NotStarted, TimedOut, Crashed, ExitCode };
    Kind kind = Kind::Ok;
    int exitCode = 0;
    QString stderrText;
};

// Runs `program args`, waits for it to finish and reports the outcome. The
// start wait and the kill grace period match the historical values.
ProcessResult runBlocking(const QString &program, const QStringList &args, int finishTimeoutMs)
{
    QProcess proc;
    proc.start(program, args);
    if (!proc.waitForStarted(ProcessStartTimeoutMs)) return {ProcessResult::Kind::NotStarted, 0, QString()};
    if (!proc.waitForFinished(finishTimeoutMs)) {
        proc.kill();
        proc.waitForFinished(ProcessKillWaitMs);
        return {ProcessResult::Kind::TimedOut, 0, QString()};
    }
    if (proc.exitStatus() != QProcess::NormalExit) {
        return {ProcessResult::Kind::Crashed, proc.exitCode(),
                QString::fromLocal8Bit(proc.readAllStandardError()).trimmed()};
    }
    if (proc.exitCode() == 0) return {ProcessResult::Kind::Ok, 0, QString()};
    return {ProcessResult::Kind::ExitCode, proc.exitCode(),
            QString::fromLocal8Bit(proc.readAllStandardError()).trimmed()};
}

// The historical delete-command messages (shown as "Fail: ...").
QString deleteErrorMessage(const ProcessResult &result)
{
    switch (result.kind) {
    case ProcessResult::Kind::Ok: return QString();
    case ProcessResult::Kind::NotStarted: return QStringLiteral("Exe not found!");
    case ProcessResult::Kind::TimedOut: return QStringLiteral("Timed out");
    case ProcessResult::Kind::Crashed: return QStringLiteral("Crashed");
    case ProcessResult::Kind::ExitCode: return QString("Exit code %1").arg(result.exitCode);
    }
    return QString();
}

#ifdef Q_OS_WIN
QString toNative(const QString &path) { return QDir::toNativeSeparators(path); }
#endif

#ifdef Q_OS_LINUX
bool findExecutable(const QString &name, QString *resolved = nullptr)
{
    const QString path = QStandardPaths::findExecutable(name);
    if (path.isEmpty()) return false;
    if (resolved) *resolved = path;
    return true;
}

#endif

} // namespace

namespace Platform {

QString casualHistoryPath()
{
    const QString appData = qEnvironmentVariable("APPDATA");
    const QString base = appData.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        : appData;
    return QDir(base).filePath(QStringLiteral("imager/casual_browsing_mode_images.json"));
}

QString desktopDirectory()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (dir.isEmpty() || !QFileInfo(dir).isDir()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    }
    if (dir.isEmpty()) dir = QDir::tempPath();
    return dir;
}

QStringList defaultCasualDirectories()
{
#ifdef Q_OS_WIN
    // Preserves the personal Windows setup; override with casualDirectories.
    return {QStringLiteral("D:/deep/Pictures"), QStringLiteral("D:/deep/Pictures/memes")};
#else
    QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (pictures.isEmpty()) {
        pictures = QDir(QStandardPaths::writableLocation(QStandardPaths::HomeLocation)).filePath("Pictures");
    }
    return {pictures, QDir(pictures).filePath("memes")};
#endif
}

#ifdef Q_OS_WIN

QString defaultMagickPath()
{
    // Kept byte-for-byte identical to the historical Windows default so existing
    // installs keep working untouched.
    return "C:\\Program Files\\ImageMagick-7.1.1-Q16-HDRI\\magick.exe";
}

QString defaultDeleteCommand() { return QStringLiteral("delet.exe"); }

QString defaultEditorCommand() { return QString(); }

QString openInEditor(const QString &filePath, const QString &editorCommand)
{
    // mspaint.exe has always been the Windows default; an explicit
    // editorCommand takes precedence.
    const QString program = isSet(editorCommand) ? editorCommand : QStringLiteral("mspaint.exe");
    if (!QProcess::startDetached(program, QStringList() << toNative(filePath))) {
        return QString("Could not launch %1").arg(program);
    }
    return QString();
}

QString revealInFileManager(const QString &filePath)
{
    if (!QProcess::startDetached("explorer.exe", QStringList() << ("/select," + toNative(filePath)))) {
        return QStringLiteral("Could not launch explorer.exe");
    }
    return QString();
}

DeleteOutcome deleteFile(const QString &filePath, const QString &deleteCommand)
{
    const QString program = isSet(deleteCommand) ? deleteCommand : defaultDeleteCommand();
    const ProcessResult result = runBlocking(program, QStringList() << toNative(filePath), ProcessFinishTimeoutMs);
    if (result.kind == ProcessResult::Kind::Ok) return DeleteOutcome::ok();
    return DeleteOutcome::failure(deleteErrorMessage(result));
}

#elif defined(Q_OS_LINUX)

QString defaultMagickPath()
{
    // ImageMagick 7 ships "magick"; ImageMagick 6 only has "convert".
    QString resolved;
    if (findExecutable("magick", &resolved)) return resolved;
    if (findExecutable("convert", &resolved)) return resolved;
    return QStringLiteral("magick"); // Let the launch fail with a clear message.
}

QString defaultDeleteCommand() { return QString(); }

QString defaultEditorCommand() { return QString(); }

QString openInEditor(const QString &filePath, const QString &editorCommand)
{
    if (isSet(editorCommand)) {
        // Accept both "gimp" and "gimp --new-instance" style values.
        const QStringList parts = QProcess::splitCommand(editorCommand);
        if (parts.isEmpty()) return QStringLiteral("editorCommand is empty");
        const QString program = parts.first();
        if (!QProcess::startDetached(program, parts.mid(1) + QStringList{filePath})) {
            return QString("Could not launch %1").arg(program);
        }
        return QString();
    }

    if (!QProcess::startDetached("xdg-open", QStringList{filePath})) {
        return QStringLiteral("Could not launch xdg-open");
    }
    return QString();
}

QString revealInFileManager(const QString &filePath)
{
    const QString absPath = QFileInfo(filePath).absoluteFilePath();

    // Ask the desktop's file manager to select the file. Nautilus, Dolphin,
    // Thunar, Nemo and Caja all implement org.freedesktop.FileManager1.
    if (findExecutable("dbus-send")) {
        const QString uri = QUrl::fromLocalFile(absPath).toString();
        const ProcessResult result = runBlocking("dbus-send", QStringList{
                "--session",
                "--dest=org.freedesktop.FileManager1",
                "--type=method_call",
                "/org/freedesktop/FileManager1",
                "org.freedesktop.FileManager1.ShowItems",
                "array:string:" + uri,
                "string:"
            }, FileManagerTimeoutMs);
        // No --print-reply: dbus-send exits 0 even when the call fails (Q18).
        if (result.kind == ProcessResult::Kind::Ok) return QString();
    }

    // Fall back to simply opening the containing folder.
    if (!QProcess::startDetached("xdg-open", QStringList{QFileInfo(absPath).absolutePath()})) {
        return QStringLiteral("Could not launch xdg-open");
    }
    return QString();
}

DeleteOutcome deleteFile(const QString &filePath, const QString &deleteCommand)
{
    if (isSet(deleteCommand)) {
        const ProcessResult result = runBlocking(deleteCommand, QStringList{filePath}, ProcessFinishTimeoutMs);
        if (result.kind == ProcessResult::Kind::Ok) return DeleteOutcome::ok();
        return DeleteOutcome::failure(deleteErrorMessage(result));
    }

    // Prefer moving to the trash over destroying data outright, in this order.
    struct TrashTool {
        const char *name;
        QStringList args;
    };
    const TrashTool trashTools[] = {
        {"gio", QStringList{"trash", filePath}},
        {"trash-put", QStringList{filePath}},
    };
    for (const TrashTool &tool : trashTools) {
        const QString program = QLatin1String(tool.name);
        if (!findExecutable(program)) continue;
        if (runBlocking(program, tool.args, ProcessFinishTimeoutMs).kind == ProcessResult::Kind::Ok)
            return DeleteOutcome::ok();
    }

    // No trash available here: let the caller confirm a permanent delete.
    return DeleteOutcome::trashUnavailable();
}

#else

QString defaultMagickPath() { return QStringLiteral("magick"); }
QString defaultDeleteCommand() { return QString(); }
QString defaultEditorCommand() { return QString(); }

QString openInEditor(const QString &, const QString &)
{
    return QStringLiteral("unsupported platform");
}

QString revealInFileManager(const QString &)
{
    return QStringLiteral("unsupported platform");
}

DeleteOutcome deleteFile(const QString &, const QString &)
{
    return DeleteOutcome::failure(QStringLiteral("unsupported platform"));
}

#endif

} // namespace Platform
