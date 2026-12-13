// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "java/JavaProject.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace loom::java {
namespace {

bool isProjectMarker(const QString& fileName)
{
    return fileName == QStringLiteral("pom.xml") || fileName == QStringLiteral("build.gradle") ||
           fileName == QStringLiteral("build.gradle.kts") || fileName == QStringLiteral("settings.gradle") ||
           fileName == QStringLiteral("settings.gradle.kts") || fileName == QStringLiteral("gradlew") ||
           fileName == QStringLiteral("mvnw") || fileName == QStringLiteral(".classpath");
}

QStringList sourceRootsFor(const QString& root)
{
    QStringList roots;
    const QStringList candidates{
        QStringLiteral("src/main/java"),
        QStringLiteral("src/test/java"),
        QStringLiteral("src/integrationTest/java"),
    };
    for (const QString& candidate : candidates) {
        const QString path = QDir(root).filePath(candidate);
        if (QFileInfo(path).isDir()) {
            roots.append(QDir::cleanPath(path));
        }
    }
    return roots;
}

} // namespace

std::optional<JavaProjectConfig> discoverJavaProject(const QString& path)
{
    QFileInfo info(path);
    QDir dir = info.isDir() ? QDir(info.absoluteFilePath()) : info.absoluteDir();

    QString rootPath;
    QString marker;
    while (true) {
        for (const QString& fileName : dir.entryList(QDir::Files | QDir::NoDotAndDotDot)) {
            if (isProjectMarker(fileName)) {
                rootPath = dir.absolutePath();
                marker = fileName;
                break;
            }
        }
        if (!rootPath.isEmpty()) {
            break;
        }
        // A directory that already contains standard Java sources also counts.
        if (QFileInfo(dir.filePath(QStringLiteral("src/main/java"))).isDir()) {
            rootPath = dir.absolutePath();
            break;
        }
        if (!dir.cdUp()) {
            break;
        }
    }

    if (rootPath.isEmpty()) {
        return std::nullopt;
    }

    JavaProjectConfig config;
    config.rootPath = QDir::cleanPath(rootPath);
    if (marker.startsWith(QStringLiteral("pom"))) {
        config.buildTool = QStringLiteral("maven");
        config.projectFile = QDir(rootPath).filePath(marker);
    } else if (marker.startsWith(QStringLiteral("build.gradle")) ||
               marker.startsWith(QStringLiteral("settings.gradle")) || marker == QStringLiteral("gradlew")) {
        config.buildTool = QStringLiteral("gradle");
        config.projectFile = QDir(rootPath).filePath(marker);
    } else {
        config.buildTool = QStringLiteral("generic");
        if (!marker.isEmpty()) {
            config.projectFile = QDir(rootPath).filePath(marker);
        }
    }

    config.sourceRoots = sourceRootsFor(config.rootPath);
    if (config.sourceRoots.isEmpty()) {
        config.sourceRoots.append(config.rootPath);
    }

    const QString jdkSources = jdkSourceArchive();
    if (!jdkSources.isEmpty()) {
        config.jdkSourceArchives.append(jdkSources);
    }
    return config;
}

QString jdkSourceArchive()
{
    QStringList homes;
    const QString javaHome = qEnvironmentVariable("JAVA_HOME");
    if (!javaHome.isEmpty()) {
        homes.append(javaHome);
    }
    const QString javac = QStandardPaths::findExecutable(QStringLiteral("javac"));
    if (!javac.isEmpty()) {
        // <jdk>/bin/javac
        homes.append(QFileInfo(javac).absoluteDir().absoluteFilePath(QStringLiteral("..")));
    }

    for (const QString& home : homes) {
        const QString candidate = QDir(home).filePath(QStringLiteral("lib/src.zip"));
        if (QFileInfo(candidate).isFile()) {
            return QDir::cleanPath(candidate);
        }
    }
    return {};
}

QStringList mavenClasspathArguments(const QString& pomPath, const QString& outputFile)
{
    return {QStringLiteral("-q"),
            QStringLiteral("-f"),
            pomPath,
            QStringLiteral("-DincludeScope=compile"),
            QStringLiteral("dependency:build-classpath"),
            QStringLiteral("-Dmdep.outputFile=%1").arg(outputFile)};
}

} // namespace loom::java
