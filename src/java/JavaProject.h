// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace loom::java {

// A Java project as seen by the native analysis. Classpath resolution is kept
// outside this struct: the caller fills classpathJars from Maven, Gradle or a
// user setting.
struct JavaProjectConfig
{
    QString rootPath;
    QString buildTool;   // "maven", "gradle", "generic" or empty
    QString projectFile; // pom.xml / build.gradle when known
    QStringList sourceRoots;
    QStringList classpathJars;
    QStringList jdkSourceArchives;
};

// Walks up from path (file or directory) until a Java project marker is
// found. Source roots and the JDK source archive are filled in; the classpath
// is left to the caller.
std::optional<JavaProjectConfig> discoverJavaProject(const QString& path);

// $JAVA_HOME/lib/src.zip (or the src.zip next to the javac found on PATH).
QString jdkSourceArchive();

// Maven command that writes the compile classpath to outputFile.
QStringList mavenClasspathArguments(const QString& pomPath, const QString& outputFile);

} // namespace loom::java
