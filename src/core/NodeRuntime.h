// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>
#include <QVector>

namespace loom {

struct NodeInstallation
{
    QString version;
    QString executable;
};

/// Node.js installations found through common version managers (nvm, fnm,
/// asdf, nodenv, n, Volta) and the system PATH, newest first.
QVector<NodeInstallation> detectNodeInstallations(const QString& homeDirectory);

/// Directory containing the node executable, suitable for prepending to PATH.
QString nodeBinDirectory(const QString& nodeExecutable);

} // namespace loom
