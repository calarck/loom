// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "app/CrashHandler.h"

#include <QDir>
#include <QStandardPaths>
#include <QString>

#include <csignal>
#include <cstdio>
#include <cstring>

#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>

#ifdef __has_include
#if __has_include(<execinfo.h>)
#include <execinfo.h>
#define LOOM_HAS_BACKTRACE 1
#endif
#endif
#endif

namespace {

char g_crashPath[4096] = {};
volatile sig_atomic_t g_handlingCrash = 0;

int crashWrite(int descriptor, const void* data, unsigned int length)
{
#ifdef Q_OS_WIN
    return _write(descriptor, data, length);
#else
    return int(::write(descriptor, data, length));
#endif
}

void writeCrashHeader(int descriptor, const char* text, int signal)
{
    char buffer[256];
    const int length = std::snprintf(buffer, sizeof(buffer), "=== Loom crash: %s (signal %d) ===\n", text, signal);
    if (length > 0) {
        crashWrite(descriptor, buffer, unsigned(length));
    }
}

#ifndef Q_OS_WIN
void crashHandler(int signal)
{
    if (g_handlingCrash) {
        ::_exit(128 + signal);
    }
    g_handlingCrash = 1;

    const int descriptor = ::open(g_crashPath, O_WRONLY | O_CREAT | O_APPEND, 0600);
    if (descriptor >= 0) {
        writeCrashHeader(descriptor, "fatal signal", signal);
#ifdef LOOM_HAS_BACKTRACE
        void* frames[64];
        const int count = ::backtrace(frames, 64);
        ::backtrace_symbols_fd(frames, count, descriptor);
#endif
        ::close(descriptor);
    }

    ::signal(signal, SIG_DFL);
    ::raise(signal);
}
#else
LONG WINAPI windowsCrashHandler(EXCEPTION_POINTERS* info)
{
    if (g_handlingCrash) {
        return EXCEPTION_EXECUTE_HANDLER;
    }
    g_handlingCrash = 1;

    const int descriptor = _open(g_crashPath, _O_WRONLY | _O_CREAT | _O_APPEND, _S_IREAD | _S_IWRITE);
    if (descriptor >= 0) {
        char buffer[256];
        const int length = std::snprintf(buffer, sizeof(buffer), "=== Loom crash: exception 0x%08lx at %p ===\n",
                                         info->ExceptionRecord->ExceptionCode, info->ExceptionRecord->ExceptionAddress);
        if (length > 0) {
            _write(descriptor, buffer, length);
        }
        _close(descriptor);
    }

    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

} // namespace

namespace loom {

void installCrashHandler()
{
    const QString directory =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/loom/logs");
    if (!QDir().mkpath(directory)) {
        return;
    }

    const QByteArray path = (directory + QStringLiteral("/crash.log")).toLocal8Bit();
    qstrncpy(g_crashPath, path.constData(), sizeof(g_crashPath));

#ifndef Q_OS_WIN
    for (int signal : {SIGSEGV, SIGABRT, SIGFPE, SIGILL, SIGBUS}) {
        ::signal(signal, crashHandler);
    }
#else
    SetUnhandledExceptionFilter(windowsCrashHandler);
#endif
}

} // namespace loom
