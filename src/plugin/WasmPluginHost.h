// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QByteArray>
#include <QString>

namespace loom {

class WasmPluginHost
{
public:
    static bool available();
    static QByteArray execute(const QString& wasmPath, const QByteArray& request, QString* errorMessage,
                              int timeoutMs = 5000);
};

} // namespace loom
