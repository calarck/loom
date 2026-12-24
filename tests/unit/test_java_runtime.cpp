// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/JavaRuntime.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>

using namespace loom;

namespace {

QString javaFileName()
{
#ifdef Q_OS_WIN
    return QStringLiteral("java.exe");
#else
    return QStringLiteral("java");
#endif
}

QString makeJdk(const QString& home, const QString& version, const QString& vendor = {})
{
    const QString executable = home + QStringLiteral("/bin/") + javaFileName();
    QDir().mkpath(QFileInfo(executable).absolutePath());
    QFile java(executable);
    if (java.open(QIODevice::WriteOnly)) {
        java.write("#!/bin/sh\n");
        java.close();
        java.setPermissions(java.permissions() | QFileDevice::ExeOwner);
    }

    QFile release(home + QStringLiteral("/release"));
    if (release.open(QIODevice::WriteOnly)) {
        QByteArray contents = "JAVA_VERSION=\"" + version.toUtf8() + "\"\n";
        if (!vendor.isEmpty()) {
            contents += "IMPLEMENTOR=\"" + vendor.toUtf8() + "\"\n";
        }
        release.write(contents);
        release.close();
    }
    return executable;
}

} // namespace

TEST_CASE("normalizes JDK home paths")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString home = dir.path() + QStringLiteral("/jdk-21");
    const QString executable = makeJdk(home, QStringLiteral("21.0.2"));

    const QString canonicalHome = QFileInfo(home).canonicalFilePath();
    REQUIRE(normalizedJavaHome(home) == canonicalHome);
    REQUIRE(normalizedJavaHome(home + QStringLiteral("/bin")) == canonicalHome);
    REQUIRE(normalizedJavaHome(executable) == canonicalHome);
    REQUIRE(normalizedJavaHome(dir.path() + QStringLiteral("/missing")).isEmpty());
    REQUIRE(normalizedJavaHome(QString()).isEmpty());
}

TEST_CASE("detects JDKs from version managers newest first")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString home = dir.path();

    makeJdk(home + QStringLiteral("/.sdkman/candidates/java/17.0.9-tem"), QStringLiteral("17.0.9"),
            QStringLiteral("Eclipse Adoptium"));
    makeJdk(home + QStringLiteral("/.jdks/jdk-21.0.2"), QStringLiteral("21.0.2"), QStringLiteral("JetBrains s.r.o."));
    makeJdk(home + QStringLiteral("/.asdf/installs/java/temurin-11.0.22"), QStringLiteral("11.0.22"),
            QStringLiteral("Eclipse Adoptium"));
    makeJdk(home + QStringLiteral("/.jenv/versions/1.8.0_392"), QStringLiteral("1.8.0_392"));

    const QString canonicalHome = QFileInfo(home).canonicalFilePath();
    QVector<JavaInstallation> found;
    for (const JavaInstallation& installation : detectJavaInstallations(home)) {
        if (installation.home.startsWith(canonicalHome)) {
            found.append(installation);
        }
    }

    REQUIRE(found.size() == 4);
    REQUIRE(found.at(0).version == QStringLiteral("21.0.2"));
    REQUIRE(found.at(0).vendor == QStringLiteral("JetBrains s.r.o."));
    REQUIRE(found.at(0).executable.endsWith(QStringLiteral("/bin/") + javaFileName()));
    REQUIRE(found.at(1).version == QStringLiteral("17.0.9"));
    REQUIRE(found.at(2).version == QStringLiteral("11.0.22"));
    REQUIRE(found.at(3).version == QStringLiteral("1.8.0_392"));
}

TEST_CASE("deduplicates JDKs referenced through symlinks")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString home = dir.path();
    const QString jdkHome = makeJdk(home + QStringLiteral("/real/jdk-21"), QStringLiteral("21.0.1"));
    QDir().mkpath(home + QStringLiteral("/.sdkman/candidates/java"));
    const QString jdkDirectory = QFileInfo(QFileInfo(jdkHome).absolutePath()).absolutePath();
    if (!QFile::link(jdkDirectory, home + QStringLiteral("/.sdkman/candidates/java/21.0.1-tem"))) {
        return;
    }

    const QString canonicalHome = QFileInfo(home).canonicalFilePath();
    int matches = 0;
    for (const JavaInstallation& installation : detectJavaInstallations(home)) {
        if (installation.home.startsWith(canonicalHome) && installation.version == QStringLiteral("21.0.1")) {
            ++matches;
        }
    }
    REQUIRE(matches == 1);
}
