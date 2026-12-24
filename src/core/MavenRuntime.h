// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>
#include <QVector>

namespace loom {

struct MavenInstallation
{
    QString version;
    QString home;
    QString executable;
};

/// Maven installations found through MAVEN_HOME/M2_HOME, PATH, common system
/// locations, version managers (SDKMAN!, asdf, mise) and the Maven wrapper
/// cache, newest first.
QVector<MavenInstallation> detectMavenInstallations(const QString& homeDirectory);

/// Resolves a Maven home, <maven>/bin or the mvn executable to the executable.
QString normalizedMavenExecutable(const QString& path);

} // namespace loom
