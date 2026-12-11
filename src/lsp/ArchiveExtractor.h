// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QByteArray>
#include <QString>

namespace loom::archive {

QByteArray gunzip(const QByteArray& data, QString* error = nullptr);
bool extractTar(const QByteArray& data, const QString& destination, QString* error = nullptr);
bool extractTarGz(const QByteArray& data, const QString& destination, QString* error = nullptr);
bool extractZip(const QByteArray& data, const QString& destination, QString* error = nullptr);

} // namespace loom::archive
