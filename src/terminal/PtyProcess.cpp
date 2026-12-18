// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "terminal/PtyProcess.h"

#include <QFile>
#include <QSocketNotifier>
#include <QStringList>
#include <QVector>

#include <algorithm>
#include <vector>

#ifdef Q_OS_WIN

#include <QMutex>
#include <QMutexLocker>
#include <atomic>
#include <thread>
#include <windows.h>

namespace loom {

namespace {

QString windowsError(const char* operation)
{
    return QStringLiteral("%1 failed (error %2)").arg(QString::fromLatin1(operation)).arg(GetLastError());
}

std::vector<wchar_t> windowsEnvironmentBlock(const QProcessEnvironment& environment)
{
    if (environment.isEmpty()) {
        return {};
    }

    QStringList entries;
    for (const QString& key : environment.keys()) {
        entries.append(key + QLatin1Char('=') + environment.value(key));
    }
    std::sort(entries.begin(), entries.end(),
              [](const QString& left, const QString& right) { return left.compare(right, Qt::CaseInsensitive) < 0; });

    std::vector<wchar_t> block;
    for (const QString& entry : entries) {
        const std::wstring wide = entry.toStdWString();
        block.insert(block.end(), wide.begin(), wide.end());
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

} // namespace

class WindowsPty : public IPty
{
public:
    explicit WindowsPty(QObject* parent) : IPty(parent) {}

    ~WindowsPty() override { stop(); }

    bool start(const QString& program, const QStringList& arguments, const QString& workingDirectory,
               const QProcessEnvironment& environment, int rows, int cols, QString* errorMessage) override
    {
        HANDLE inputRead = nullptr;
        HANDLE outputWrite = nullptr;
        if (!CreatePipe(&inputRead, &m_inputWrite, nullptr, 0) ||
            !CreatePipe(&m_outputRead, &outputWrite, nullptr, 0)) {
            if (errorMessage) {
                *errorMessage = windowsError("CreatePipe");
            }
            return false;
        }

        const COORD size{static_cast<SHORT>(cols), static_cast<SHORT>(rows)};
        if (FAILED(CreatePseudoConsole(size, inputRead, outputWrite, 0, &m_console))) {
            if (errorMessage) {
                *errorMessage = windowsError("CreatePseudoConsole");
            }
            return false;
        }

        CloseHandle(inputRead);
        CloseHandle(outputWrite);

        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);

        SIZE_T attributeSize = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &attributeSize);
        startup.lpAttributeList =
            reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(HeapAlloc(GetProcessHeap(), 0, attributeSize));
        if (!startup.lpAttributeList ||
            !InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &attributeSize)) {
            if (errorMessage) {
                *errorMessage = windowsError("InitializeProcThreadAttributeList");
            }
            return false;
        }

        if (!UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, m_console,
                                       sizeof(m_console), nullptr, nullptr)) {
            if (errorMessage) {
                *errorMessage = windowsError("UpdateProcThreadAttribute");
            }
            return false;
        }

        QString commandLine = QStringLiteral("\"%1\"").arg(program);
        for (const QString& argument : arguments) {
            QString quoted = argument;
            quoted.replace(QLatin1Char('"'), QStringLiteral("\\\""));
            commandLine += QStringLiteral(" \"%1\"").arg(quoted);
        }

        std::wstring command = commandLine.toStdWString();
        std::wstring directory = workingDirectory.toStdWString();
        std::vector<wchar_t> environmentBlock = windowsEnvironmentBlock(environment);
        DWORD creationFlags = EXTENDED_STARTUPINFO_PRESENT;
        if (!environmentBlock.empty()) {
            creationFlags |= CREATE_UNICODE_ENVIRONMENT;
        }

        if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, creationFlags,
                            environmentBlock.empty() ? nullptr : environmentBlock.data(),
                            directory.empty() ? nullptr : directory.data(), &startup.StartupInfo, &m_processInfo)) {
            if (errorMessage) {
                *errorMessage = windowsError("CreateProcessW");
            }
            return false;
        }

        DeleteProcThreadAttributeList(startup.lpAttributeList);
        HeapFree(GetProcessHeap(), 0, startup.lpAttributeList);

        m_running = true;
        m_reader = std::thread([this] {
            char buffer[8192];
            DWORD read = 0;
            while (m_running && ReadFile(m_outputRead, buffer, sizeof(buffer), &read, nullptr) && read > 0) {
                const QByteArray data(buffer, int(read));
                QMetaObject::invokeMethod(this, [this, data] { emit dataReceived(data); }, Qt::QueuedConnection);
            }

            DWORD exitCode = 0;
            GetExitCodeProcess(m_processInfo.hProcess, &exitCode);
            QMetaObject::invokeMethod(this, [this, exitCode] { emit exited(int(exitCode)); }, Qt::QueuedConnection);
        });

        return true;
    }

    void write(const QByteArray& data) override
    {
        QMutexLocker locker(&m_writeMutex);
        if (!m_inputWrite) {
            return;
        }
        DWORD written = 0;
        WriteFile(m_inputWrite, data.constData(), DWORD(data.size()), &written, nullptr);
    }

    void resize(int rows, int cols) override
    {
        if (m_console) {
            const COORD size{static_cast<SHORT>(cols), static_cast<SHORT>(rows)};
            ResizePseudoConsole(m_console, size);
        }
    }

    bool hasForegroundProcess() const override { return false; }

    void stop() override
    {
        if (!m_running.exchange(false)) {
            return;
        }

        if (m_console) {
            ClosePseudoConsole(m_console);
            m_console = nullptr;
        }
        if (m_processInfo.hProcess) {
            TerminateProcess(m_processInfo.hProcess, 0);
            WaitForSingleObject(m_processInfo.hProcess, 2000);
        }
        if (m_reader.joinable()) {
            m_reader.join();
        }
        if (m_processInfo.hProcess) {
            CloseHandle(m_processInfo.hProcess);
            m_processInfo.hProcess = nullptr;
        }
        if (m_processInfo.hThread) {
            CloseHandle(m_processInfo.hThread);
            m_processInfo.hThread = nullptr;
        }
        if (m_inputWrite) {
            CloseHandle(m_inputWrite);
            m_inputWrite = nullptr;
        }
        if (m_outputRead) {
            CloseHandle(m_outputRead);
            m_outputRead = nullptr;
        }
    }

private:
    HPCON m_console = nullptr;
    HANDLE m_inputWrite = nullptr;
    HANDLE m_outputRead = nullptr;
    PROCESS_INFORMATION m_processInfo{};
    std::thread m_reader;
    std::atomic<bool> m_running{false};
    QMutex m_writeMutex;
};

IPty* createPty(QObject* parent) { return new WindowsPty(parent); }

} // namespace loom

#else

#include <QDir>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#ifdef Q_OS_MACOS
#include <util.h>
#else
#include <pty.h>
#endif

namespace loom {

namespace {

/// Pids that belong to the terminal session led by @p sessionLeader.
/// forkpty() makes the shell a session leader and every job it starts (npm,
/// node, ...) inherits that session, even when job control puts it in another
/// process group.
QList<pid_t> sessionProcesses(pid_t sessionLeader)
{
    QList<pid_t> processes;
#ifdef Q_OS_LINUX
    const QStringList entries = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& entry : entries) {
        bool ok = false;
        const pid_t pid = entry.toInt(&ok);
        if (!ok || pid == ::getpid()) {
            continue;
        }

        QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));
        if (!stat.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QByteArray contents = stat.readAll();
        const int closing = contents.lastIndexOf(')');
        if (closing < 0) {
            continue;
        }
        // Fields after the command name: state, ppid, pgrp, session, ...
        const QList<QByteArray> fields = contents.mid(closing + 2).split(' ');
        if (fields.size() > 3 && fields.at(3).toInt() == sessionLeader) {
            processes.append(pid);
        }
    }
#else
    Q_UNUSED(sessionLeader);
#endif
    return processes;
}

} // namespace

class UnixPty : public IPty
{
public:
    explicit UnixPty(QObject* parent) : IPty(parent) {}

    ~UnixPty() override { stop(); }

    bool start(const QString& program, const QStringList& arguments, const QString& workingDirectory,
               const QProcessEnvironment& environment, int rows, int cols, QString* errorMessage) override
    {
        struct winsize size{};
        size.ws_row = static_cast<unsigned short>(qMax(1, rows));
        size.ws_col = static_cast<unsigned short>(qMax(1, cols));

        int master = -1;
        const pid_t child = ::forkpty(&master, nullptr, nullptr, &size);
        if (child < 0) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("forkpty failed: %1").arg(QString::fromLocal8Bit(strerror(errno)));
            }
            return false;
        }

        if (child == 0) {
            if (!workingDirectory.isEmpty()) {
                const QByteArray directory = QFile::encodeName(workingDirectory);
                ::chdir(directory.constData());
            }

            for (const QString& key : environment.keys()) {
                const QByteArray name = key.toLocal8Bit();
                const QByteArray value = environment.value(key).toLocal8Bit();
                ::setenv(name.constData(), value.constData(), 1);
            }
            ::setenv("TERM", "xterm-256color", 1);
            ::setenv("COLORTERM", "truecolor", 1);

            const QByteArray programBytes = QFile::encodeName(program);
            QList<QByteArray> encoded;
            encoded.append(programBytes);
            for (const QString& argument : arguments) {
                encoded.append(QFile::encodeName(argument));
            }

            QVector<char*> argv;
            argv.reserve(encoded.size() + 1);
            for (QByteArray& item : encoded) {
                argv.append(item.data());
            }
            argv.append(nullptr);

            ::execvp(programBytes.constData(), argv.data());
            ::_exit(127);
        }

        m_masterFd = master;
        m_childPid = child;

        const int flags = ::fcntl(m_masterFd, F_GETFL, 0);
        ::fcntl(m_masterFd, F_SETFL, flags | O_NONBLOCK);

        m_readNotifier = new QSocketNotifier(m_masterFd, QSocketNotifier::Read, this);
        connect(m_readNotifier, &QSocketNotifier::activated, this, &UnixPty::readData);

        return true;
    }

    void write(const QByteArray& data) override
    {
        if (m_masterFd < 0) {
            return;
        }
        m_writeBuffer.append(data);
        flushWrites();
    }

    void resize(int rows, int cols) override
    {
        if (m_masterFd < 0) {
            return;
        }

        struct winsize size{};
        size.ws_row = static_cast<unsigned short>(qMax(1, rows));
        size.ws_col = static_cast<unsigned short>(qMax(1, cols));
        ::ioctl(m_masterFd, TIOCSWINSZ, &size);

        if (m_childPid > 0) {
            ::kill(m_childPid, SIGWINCH);
        }
    }

    bool hasForegroundProcess() const override
    {
        if (m_childPid <= 0 || m_masterFd < 0) {
            return false;
        }
        const pid_t foreground = ::tcgetpgrp(m_masterFd);
        return foreground > 0 && foreground != m_childPid;
    }

    void stop() override
    {
        if (m_readNotifier) {
            m_readNotifier->setEnabled(false);
        }
        if (m_writeNotifier) {
            m_writeNotifier->setEnabled(false);
        }

        if (m_childPid > 0) {
            // The shell is a session leader created by forkpty(). Signal the
            // whole session, not just the shell, so jobs it started (node,
            // npm, ...) do not outlive Loom and keep holding their ports.
            if (m_masterFd >= 0) {
                const pid_t foreground = ::tcgetpgrp(m_masterFd);
                if (foreground > 0) {
                    ::kill(-foreground, SIGHUP);
                    ::kill(-foreground, SIGCONT);
                }
            }
            ::kill(-m_childPid, SIGHUP);
            ::kill(-m_childPid, SIGCONT);
            const QList<pid_t> processes = sessionProcesses(m_childPid);
            for (pid_t pid : processes) {
                ::kill(pid, SIGHUP);
                ::kill(pid, SIGCONT);
            }
        }

        if (m_masterFd >= 0) {
            ::close(m_masterFd);
            m_masterFd = -1;
        }
        if (m_childPid > 0) {
            int status = 0;
            ::waitpid(m_childPid, &status, WNOHANG);
            m_childPid = -1;
        }
    }

private:
    void readData()
    {
        char buffer[65536];
        for (;;) {
            const ssize_t count = ::read(m_masterFd, buffer, sizeof(buffer));
            if (count > 0) {
                emit dataReceived(QByteArray(buffer, int(count)));
                continue;
            }
            if (count == 0) {
                finish();
                return;
            }
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return;
            }
            if (errno == EIO) {
                finish();
                return;
            }
            return;
        }
    }

    void flushWrites()
    {
        while (!m_writeBuffer.isEmpty() && m_masterFd >= 0) {
            const ssize_t written = ::write(m_masterFd, m_writeBuffer.constData(), size_t(m_writeBuffer.size()));
            if (written > 0) {
                m_writeBuffer.remove(0, int(written));
                continue;
            }
            if (written < 0 && errno == EINTR) {
                continue;
            }
            if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                break;
            }
            m_writeBuffer.clear();
            break;
        }

        if (m_writeBuffer.isEmpty()) {
            if (m_writeNotifier) {
                m_writeNotifier->setEnabled(false);
            }
            return;
        }

        if (!m_writeNotifier && m_masterFd >= 0) {
            m_writeNotifier = new QSocketNotifier(m_masterFd, QSocketNotifier::Write, this);
            connect(m_writeNotifier, &QSocketNotifier::activated, this, &UnixPty::flushWrites);
        }
        if (m_writeNotifier) {
            m_writeNotifier->setEnabled(true);
        }
    }

    void finish()
    {
        if (m_finished) {
            return;
        }
        m_finished = true;

        if (m_readNotifier) {
            m_readNotifier->setEnabled(false);
        }
        if (m_writeNotifier) {
            m_writeNotifier->setEnabled(false);
        }
        if (m_masterFd >= 0) {
            ::close(m_masterFd);
            m_masterFd = -1;
        }

        int status = 0;
        if (m_childPid > 0) {
            ::waitpid(m_childPid, &status, 0);
            m_childPid = -1;
        }

        emit exited(WIFEXITED(status) ? WEXITSTATUS(status) : -1);
    }

    int m_masterFd = -1;
    pid_t m_childPid = -1;
    QSocketNotifier* m_readNotifier = nullptr;
    QSocketNotifier* m_writeNotifier = nullptr;
    QByteArray m_writeBuffer;
    bool m_finished = false;
};

IPty* createPty(QObject* parent) { return new UnixPty(parent); }

} // namespace loom

#endif
