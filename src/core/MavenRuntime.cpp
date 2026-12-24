// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/MavenRuntime.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QVersionNumber>

#include <algorithm>

namespace loom {
namespace {

QStringList mavenExecutableNames()
{
#ifdef Q_OS_WIN
    return {QStringLiteral("mvn.cmd"), QStringLiteral("mvn.bat"), QStringLiteral("mvn")};
#else
    return {QStringLiteral("mvn")};
#endif
}

QString executablePath(const QString& candidate)
{
    const QFileInfo info(candidate);
    if (!info.isFile()) {
        return {};
    }
#ifndef Q_OS_WIN
    if (!info.isExecutable()) {
        return {};
    }
#endif
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? QDir::cleanPath(info.absoluteFilePath()) : canonical;
}

int versionRank(const QString& version)
{
    QString text = version;
    int length = 0;
    while (length < text.size() && (text.at(length).isDigit() || text.at(length) == QLatin1Char('.'))) {
        ++length;
    }
    text.truncate(length);
    while (text.endsWith(QLatin1Char('.'))) {
        text.chop(1);
    }
    if (text.isEmpty() || !text.at(0).isDigit()) {
        return -1;
    }
    const QVersionNumber number = QVersionNumber::fromString(text);
    return number.isNull() ? -1
                           : number.majorVersion() * 1000000 + number.minorVersion() * 1000 + number.microVersion();
}

QString versionFromPath(const QString& home)
{
    static const QRegularExpression digits(QStringLiteral(R"((\d+(?:\.\d+)*))"));
    const QString name = QFileInfo(home).fileName();
    const QRegularExpressionMatch match = digits.match(name);
    return match.hasMatch() ? match.captured(1) : QString();
}

QString versionFromLib(const QString& home)
{
    static const QRegularExpression jarPattern(QStringLiteral(R"(^maven-core-(.+)\.jar$)"));
    const QStringList jars = QDir(QDir(home).filePath(QStringLiteral("lib")))
                                 .entryList({QStringLiteral("maven-core-*.jar")}, QDir::Files, QDir::Name);
    QString best;
    for (const QString& jar : jars) {
        const QRegularExpressionMatch match = jarPattern.match(jar);
        if (!match.hasMatch()) {
            continue;
        }
        const QString version = match.captured(1);
        if (best.isEmpty() || versionRank(version) > versionRank(best)) {
            best = version;
        }
    }
    return best;
}

void addExecutable(QVector<MavenInstallation>& installations, QSet<QString>& seen, const QString& candidate,
                   const QString& fallbackVersion = {})
{
    const QString executable = normalizedMavenExecutable(candidate);
    if (executable.isEmpty()) {
        return;
    }

    const QFileInfo executableInfo(executable);
    const QDir binDirectory = executableInfo.absoluteDir();
    const QString home = binDirectory.dirName().compare(QStringLiteral("bin"), Qt::CaseInsensitive) == 0
                             ? QDir::cleanPath(binDirectory.absoluteFilePath(QStringLiteral("..")))
                             : QDir::cleanPath(binDirectory.absolutePath());
    const QFileInfo homeInfo(home);
    const QString canonicalHome = homeInfo.canonicalFilePath();
    if (canonicalHome.isEmpty() || seen.contains(canonicalHome)) {
        return;
    }

    QString version = versionFromLib(canonicalHome);
    if (version.isEmpty()) {
        version = versionFromPath(canonicalHome);
    }
    if (version.isEmpty()) {
        version = fallbackVersion;
    }
    if (version.isEmpty()) {
        version = homeInfo.fileName();
    }

    seen.insert(canonicalHome);
    installations.append(MavenInstallation{version, canonicalHome, executable});
}

void scanDirectory(QVector<MavenInstallation>& installations, QSet<QString>& seen, const QString& root)
{
    const QFileInfoList entries = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& entry : entries) {
        addExecutable(installations, seen, entry.absoluteFilePath(), entry.fileName());
    }
}

void scanPrefixedDirectory(QVector<MavenInstallation>& installations, QSet<QString>& seen, const QString& root,
                           const QString& prefix)
{
    const QFileInfoList entries = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& entry : entries) {
        if (entry.fileName().startsWith(prefix, Qt::CaseInsensitive)) {
            addExecutable(installations, seen, entry.absoluteFilePath(), entry.fileName());
        }
    }
}

void scanWrapperDistributions(QVector<MavenInstallation>& installations, QSet<QString>& seen, const QString& root)
{
    if (!QFileInfo(root).isDir()) {
        return;
    }
    QDirIterator iterator(root, mavenExecutableNames(), QDir::Files, QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        addExecutable(installations, seen, iterator.next());
    }
}

} // namespace

QString normalizedMavenExecutable(const QString& path)
{
    if (path.trimmed().isEmpty()) {
        return {};
    }

    const QFileInfo info(path);
    if (info.isFile()) {
        return executablePath(path);
    }
    if (!info.isDir()) {
        return {};
    }

    const QDir directory(path);
    for (const QString& name : mavenExecutableNames()) {
        const QString inBin = executablePath(directory.filePath(QStringLiteral("bin/") + name));
        if (!inBin.isEmpty()) {
            return inBin;
        }
    }
    // The user may have picked <maven>/bin instead of the Maven home.
    for (const QString& name : mavenExecutableNames()) {
        const QString inDirectory = executablePath(directory.filePath(name));
        if (!inDirectory.isEmpty()) {
            return inDirectory;
        }
    }
    return {};
}

QVector<MavenInstallation> detectMavenInstallations(const QString& homeDirectory)
{
    QVector<MavenInstallation> installations;
    QSet<QString> seen;

    addExecutable(installations, seen, qEnvironmentVariable("MAVEN_HOME"), QStringLiteral("system"));
    addExecutable(installations, seen, qEnvironmentVariable("M2_HOME"), QStringLiteral("system"));

    for (const QString& name : {QStringLiteral("mvn"), QStringLiteral("mvn.cmd")}) {
        const QString maven = QStandardPaths::findExecutable(name);
        if (!maven.isEmpty()) {
            addExecutable(installations, seen, maven, QStringLiteral("system"));
        }
    }

    scanDirectory(installations, seen, homeDirectory + QStringLiteral("/.sdkman/candidates/maven"));
    scanDirectory(installations, seen, homeDirectory + QStringLiteral("/.asdf/installs/maven"));
    scanDirectory(installations, seen, homeDirectory + QStringLiteral("/.local/share/mise/installs/maven"));
    scanWrapperDistributions(installations, seen, homeDirectory + QStringLiteral("/.m2/wrapper/dists"));

    addExecutable(installations, seen, QStringLiteral("/usr/share/maven"));
    addExecutable(installations, seen, QStringLiteral("/usr/local/maven"));
    addExecutable(installations, seen, QStringLiteral("/opt/maven"));
    addExecutable(installations, seen, QStringLiteral("/opt/apache-maven"));
    scanPrefixedDirectory(installations, seen, QStringLiteral("/opt"), QStringLiteral("apache-maven"));
    scanPrefixedDirectory(installations, seen, QStringLiteral("/opt"), QStringLiteral("maven"));
    scanPrefixedDirectory(installations, seen, QStringLiteral("/usr/local"), QStringLiteral("apache-maven"));

    addExecutable(installations, seen, QStringLiteral("/opt/homebrew/opt/maven"));
    addExecutable(installations, seen, QStringLiteral("/usr/local/opt/maven"));
    addExecutable(installations, seen, QStringLiteral("/home/linuxbrew/.linuxbrew/opt/maven"));

    for (const char* variable : {"ProgramFiles", "ProgramFiles(x86)", "ProgramW6432"}) {
        const QString programs = qEnvironmentVariable(variable);
        if (programs.isEmpty()) {
            continue;
        }
        scanPrefixedDirectory(installations, seen, programs, QStringLiteral("apache-maven"));
        scanPrefixedDirectory(installations, seen, programs + QStringLiteral("/Apache"), QStringLiteral("maven"));
        scanPrefixedDirectory(installations, seen, programs + QStringLiteral("/Apache Software Foundation"),
                              QStringLiteral("maven"));
    }

    std::stable_sort(installations.begin(), installations.end(),
                     [](const MavenInstallation& left, const MavenInstallation& right) {
                         return versionRank(left.version) > versionRank(right.version);
                     });
    return installations;
}

} // namespace loom
