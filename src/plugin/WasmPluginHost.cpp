// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "plugin/WasmPluginHost.h"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace loom {

bool WasmPluginHost::available() { return !QStandardPaths::findExecutable(QStringLiteral("wasmer")).isEmpty(); }

QByteArray WasmPluginHost::execute(const QString& wasmPath, const QByteArray& request, QString* errorMessage,
                                   int timeoutMs)
{
    const QString wasmer = QStandardPaths::findExecutable(QStringLiteral("wasmer"));
    if (wasmer.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("wasmer is not installed");
        }
        return {};
    }
    if (!QFileInfo::exists(wasmPath)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("WASM module not found: %1").arg(wasmPath);
        }
        return {};
    }

    QProcess process;
    process.setProgram(wasmer);
    process.setArguments({QStringLiteral("run"), QFileInfo(wasmPath).absoluteFilePath()});
    process.start();

    if (!process.waitForStarted(3000)) {
        if (errorMessage) {
            *errorMessage = process.errorString();
        }
        return {};
    }

    process.write(request);
    process.closeWriteChannel();

    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished();
        if (errorMessage) {
            *errorMessage = QStringLiteral("WASM plugin timed out");
        }
        return {};
    }

    if (process.exitCode() != 0) {
        if (errorMessage) {
            *errorMessage = QString::fromUtf8(process.readAllStandardError());
        }
        return {};
    }

    return process.readAllStandardOutput();
}

} // namespace loom
