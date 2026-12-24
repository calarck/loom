// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>
#include <QVector>

namespace loom {

struct JavaInstallation
{
    QString version;
    QString vendor;
    QString home;
    QString executable;
};

/// JDKs installed on this machine, found through JAVA_HOME, PATH, common
/// system locations, version managers (SDKMAN!, jenv, asdf, mise) and
/// toolchain caches (Gradle, IntelliJ), newest first.
QVector<JavaInstallation> detectJavaInstallations(const QString& homeDirectory);

/// Resolves a JDK home, <jdk>/bin or <jdk>/bin/java to the JDK home.
QString normalizedJavaHome(const QString& path);

} // namespace loom
