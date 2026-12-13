// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/NodeRuntime.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>

using namespace loom;

namespace {

QString makeExecutable(const QString& root, const QString& relativePath)
{
    const QString path = root + QLatin1Char('/') + relativePath;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    file.write("#!/bin/sh\n");
    file.close();
    file.setPermissions(file.permissions() | QFileDevice::ExeOwner);
    return path;
}

QString nodeFileName()
{
#ifdef Q_OS_WIN
    return QStringLiteral("node.exe");
#else
    return QStringLiteral("node");
#endif
}

} // namespace

TEST_CASE("detects node installations from version managers")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString home = dir.path();

    makeExecutable(home, QStringLiteral(".nvm/versions/node/v18.19.0/bin/") + nodeFileName());
    makeExecutable(home, QStringLiteral(".nvm/versions/node/v20.11.1/bin/") + nodeFileName());
    makeExecutable(home, QStringLiteral(".fnm/node-versions/v22.2.0/installation/bin/") + nodeFileName());

    const QString canonicalHome = QFileInfo(home).canonicalFilePath();
    QStringList versions;
    for (const NodeInstallation& installation : detectNodeInstallations(home)) {
        if (installation.executable.startsWith(canonicalHome)) {
            versions.append(installation.version);
        }
    }

    REQUIRE(versions == QStringList{QStringLiteral("v22.2.0"), QStringLiteral("v20.11.1"), QStringLiteral("v18.19.0")});
}

TEST_CASE("node bin directory is the executable's parent")
{
#ifdef Q_OS_WIN
    // A drive-less path is resolved against the current drive on Windows.
    const QString executable = QStringLiteral("C:/opt/node/v20/bin/node.exe");
    const QString expected = QStringLiteral("C:/opt/node/v20/bin");
#else
    const QString executable = QStringLiteral("/opt/node/v20/bin/node");
    const QString expected = QStringLiteral("/opt/node/v20/bin");
#endif
    REQUIRE(QDir::fromNativeSeparators(nodeBinDirectory(executable)) == expected);
    REQUIRE(nodeBinDirectory(QString()).isEmpty());
}
