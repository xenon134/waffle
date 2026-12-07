#pragma once

// FakeTool: a tiny executable written into a temp bin directory.
//
// It always logs its argv (NUL-separated, one call marker per invocation) so
// tests can assert the exact arguments, the number of calls and their order -
// an argument containing spaces or newlines stays one argument. Optional
// behavior: exit code, sleep, crash, copy a file to the Nth argument (emulates
// ImageMagick), write garbage to the Nth argument, write to stderr.
//
// Pair it with TestPath, which makes PATH contain only the fake bin directory,
// so real gio/trash-put/xdg-open/dbus-send/magick can never run.

#include "test_env.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QStringList>

class FakeTool {
public:
    FakeTool(const QString &binDir, const QString &name)
        : m_binDir(binDir), m_name(name),
          m_scriptPath(QDir(binDir).filePath(name)),
          m_logPath(QDir(binDir).filePath(name + QStringLiteral(".log")))
    {
        QDir().mkpath(binDir);
        writeScript();
    }

    FakeTool &exitCode(int code) { m_exitCode = code; writeScript(); return *this; }
    FakeTool &sleepSeconds(double seconds) { m_sleepSeconds = seconds; writeScript(); return *this; }
    FakeTool &crash() { m_crash = true; writeScript(); return *this; }
    FakeTool &copyToArg(const QString &sourceFile, int argNumber)
    {
        m_copySource = sourceFile;
        m_copyArg = argNumber;
        writeScript();
        return *this;
    }
    FakeTool &garbageToArg(int argNumber) { m_garbageArg = argNumber; writeScript(); return *this; }
    FakeTool &stderrText(const QByteArray &text) { m_stderr = text; writeScript(); return *this; }

    QString path() const { return m_scriptPath; }
    QString logPath() const { return m_logPath; }

    QList<QStringList> calls() const
    {
        QList<QStringList> calls;
        QFile log(logPath());
        if (!log.open(QIODevice::ReadOnly)) return calls;
        const QByteArray data = log.readAll();
        const QByteArray marker("@@END@@\n");
        int pos = 0;
        for (;;) {
            const int end = data.indexOf(marker, pos);
            if (end < 0) break;
            QByteArray chunk = data.mid(pos, end - pos);
            pos = end + marker.size();
            QStringList args;
            if (!chunk.isEmpty()) {
                if (chunk.endsWith('\0')) chunk.chop(1);
                for (const QByteArray &raw : chunk.split('\0')) args << QString::fromUtf8(raw);
            }
            calls << args;
        }
        return calls;
    }

    int callCount() const { return calls().size(); }
    void clearLog() { QFile::remove(logPath()); }

    // Cross-tool call order: every fake in the same bin directory appends its
    // name to <binDir>/call_order.log, so tests can assert "gio" before "trash-put".
    static QStringList callOrder(const QString &binDir)
    {
        QStringList order;
        QFile file(QDir(binDir).filePath(QStringLiteral("call_order.log")));
        if (!file.open(QIODevice::ReadOnly)) return order;
        for (const QByteArray &line : file.readAll().split('\n'))
            if (!line.isEmpty()) order << QString::fromUtf8(line);
        return order;
    }

private:
    static QString shellQuote(const QString &value)
    {
        QString quoted = value;
        quoted.replace(QLatin1Char('\''), QLatin1String("'\\''"));
        return QLatin1Char('\'') + quoted + QLatin1Char('\'');
    }

    void writeScript()
    {
#ifdef Q_OS_WIN
        // Best-effort Windows fake; the Linux script below is the one the
        // Linux suites exercise.
        QString script = "@echo off\r\n";
        script += QString("echo %* >> %1\r\n").arg(shellQuote(m_logPath));
        if (m_sleepSeconds > 0) script += QString("ping -n %1 127.0.0.1 >nul\r\n").arg(int(m_sleepSeconds) + 1);
        if (!m_stderr.isEmpty()) script += QString("echo %1 1>&2\r\n").arg(QString::fromUtf8(m_stderr));
        script += QString("exit /b %1\r\n").arg(m_exitCode);
#else
        QString script = "#!/bin/sh\n";
        script += QString("LOG=%1\n").arg(shellQuote(m_logPath));
        script += "{\n  printf '%s\\0' \"$@\"\n  printf '@@END@@\\n'\n} >> \"$LOG\"\n";
        script += QString("printf '%s\\n' %1 >> %2\n")
                      .arg(shellQuote(m_name))
                      .arg(shellQuote(QDir(m_binDir).filePath(QStringLiteral("call_order.log"))));
        if (m_sleepSeconds > 0) script += QString("/bin/sleep %1\n").arg(m_sleepSeconds);
        if (!m_stderr.isEmpty())
            script += QString("printf '%%s\\n' %1 >&2\n").arg(shellQuote(QString::fromUtf8(m_stderr)));
        if (m_copyArg > 0) {
            script += QString("( shift %1; /bin/cp -- %2 \"$1\" )\n")
                          .arg(m_copyArg - 1)
                          .arg(shellQuote(m_copySource));
        }
        if (m_garbageArg > 0) {
            script += QString("( shift %1; printf 'garbage' > \"$1\" )\n").arg(m_garbageArg - 1);
        }
        if (m_crash) script += "kill -SEGV $$\n";
        script += QString("exit %1\n").arg(m_exitCode);
#endif
        QFile file(m_scriptPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) qFatal("could not write fake tool");
        file.write(script.toLocal8Bit());
        file.close();
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                            | QFileDevice::ReadGroup | QFileDevice::ExeGroup
                            | QFileDevice::ReadOther | QFileDevice::ExeOther);
    }

    QString m_binDir;
    QString m_name;
    QString m_scriptPath;
    QString m_logPath;
    int m_exitCode = 0;
    double m_sleepSeconds = 0;
    bool m_crash = false;
    QString m_copySource;
    int m_copyArg = 0;
    int m_garbageArg = 0;
    QByteArray m_stderr;
};

// Sets PATH to only the fake bin directory for the lifetime of the object.
class TestPath {
public:
    explicit TestPath(const QString &binDir) : m_env("PATH", QFile::encodeName(binDir)) {}

private:
    ScopedEnv m_env;
};
