// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/PathFilter.h"

#include <QStringList>

namespace loom {

bool isIgnoredPath(const QString& relativePath)
{
    static const QStringList ignored{
        QStringLiteral(".git"),        QStringLiteral("node_modules"), QStringLiteral("build"),
        QStringLiteral("target"),      QStringLiteral(".venv"),        QStringLiteral("venv"),
        QStringLiteral("__pycache__"), QStringLiteral(".idea"),        QStringLiteral(".cache"),
        QStringLiteral("dist"),        QStringLiteral("out"),          QStringLiteral(".loom"),
    };

    for (const QString& part : relativePath.split(QLatin1Char('/'))) {
        if (ignored.contains(part)) {
            return true;
        }
    }
    return false;
}

} // namespace loom
