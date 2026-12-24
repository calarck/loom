// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/MavenRuntime.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>

using namespace loom;

namespace {

QString mavenFileName()
{
#ifdef Q_OS_WIN
    return QStringLiteral("mvn.cmd");
#else
    return QStringLiteral("mvn");
#endif
}

QString makeMaven(const QString& home, const QString& version)
{
    const QString executable = home + QStringLiteral("/bin/") + mavenFileName();
    QDir().mkpath(QFileInfo(executable).absolutePath());
    QFile mvn(executable);
    if (mvn.open(QIODevice::WriteOnly)) {
        mvn.write("#!/bin/sh\n");
        mvn.close();
        mvn.setPermissions(mvn.permissions() | QFileDevice::ExeOwner);
    }

    QDir().mkpath(home + QStringLiteral("/lib"));
    QFile core(home + QStringLiteral("/lib/maven-core-") + version + QStringLiteral(".jar"));
    if (core.open(QIODevice::WriteOnly)) {
        core.write("jar");
        core.close();
    }
    return executable;
}

} // namespace

TEST_CASE("normalizes Maven home and executable paths")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString home = dir.path() + QStringLiteral("/apache-maven-3.9.6");
    const QString executable = makeMaven(home, QStringLiteral("3.9.6"));

    const QString canonicalExecutable = QFileInfo(executable).canonicalFilePath();
    REQUIRE(normalizedMavenExecutable(home) == canonicalExecutable);
    REQUIRE(normalizedMavenExecutable(home + QStringLiteral("/bin")) == canonicalExecutable);
    REQUIRE(normalizedMavenExecutable(executable) == canonicalExecutable);
    REQUIRE(normalizedMavenExecutable(dir.path() + QStringLiteral("/missing")).isEmpty());
    REQUIRE(normalizedMavenExecutable(QString()).isEmpty());
}

TEST_CASE("detects Maven installations newest first")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString home = dir.path();

    makeMaven(home + QStringLiteral("/.sdkman/candidates/maven/3.8.8"), QStringLiteral("3.8.8"));
    makeMaven(home + QStringLiteral("/.asdf/installs/maven/3.9.6"), QStringLiteral("3.9.6"));
    makeMaven(home + QStringLiteral("/.local/share/mise/installs/maven/3.9.9"), QStringLiteral("3.9.9"));

    const QString canonicalHome = QFileInfo(home).canonicalFilePath();
    QVector<MavenInstallation> found;
    for (const MavenInstallation& installation : detectMavenInstallations(home)) {
        if (installation.home.startsWith(canonicalHome)) {
            found.append(installation);
        }
    }

    REQUIRE(found.size() == 3);
    REQUIRE(found.at(0).version == QStringLiteral("3.9.9"));
    REQUIRE(found.at(1).version == QStringLiteral("3.9.6"));
    REQUIRE(found.at(2).version == QStringLiteral("3.8.8"));
    REQUIRE(found.at(0).executable.endsWith(QStringLiteral("/bin/") + mavenFileName()));
}

TEST_CASE("deduplicates Maven installations referenced through symlinks")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString home = dir.path();
    const QString executable = makeMaven(home + QStringLiteral("/real/apache-maven-3.9.6"), QStringLiteral("3.9.6"));
    const QString mavenHome = QFileInfo(QFileInfo(executable).absolutePath()).absolutePath();
    QDir().mkpath(home + QStringLiteral("/.sdkman/candidates/maven"));
    if (!QFile::link(mavenHome, home + QStringLiteral("/.sdkman/candidates/maven/3.9.6"))) {
        return;
    }

    const QString canonicalHome = QFileInfo(home).canonicalFilePath();
    int matches = 0;
    for (const MavenInstallation& installation : detectMavenInstallations(home)) {
        if (installation.home.startsWith(canonicalHome) && installation.version == QStringLiteral("3.9.6")) {
            ++matches;
        }
    }
    REQUIRE(matches == 1);
}
