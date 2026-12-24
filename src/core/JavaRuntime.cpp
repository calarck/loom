// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/JavaRuntime.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QVersionNumber>

#include <algorithm>

namespace loom {
namespace {

QString javaExecutableName()
{
#ifdef Q_OS_WIN
    return QStringLiteral("java.exe");
#else
    return QStringLiteral("java");
#endif
}

QString javaExecutableIn(const QString& home)
{
    return QDir(home).filePath(QStringLiteral("bin/") + javaExecutableName());
}

QString releaseField(const QString& home, const QString& key)
{
    QFile file(QDir(home).filePath(QStringLiteral("release")));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }

    const QString prefix = key + QLatin1Char('=');
    const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    for (const QString& rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (!line.startsWith(prefix)) {
            continue;
        }
        QString value = line.mid(prefix.size()).trimmed();
        if (value.size() >= 2 && ((value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"'))) ||
                                  (value.startsWith(QLatin1Char('\'')) && value.endsWith(QLatin1Char('\''))))) {
            value = value.mid(1, value.size() - 2);
        }
        return value;
    }
    return {};
}

QString versionFromPath(const QString& home)
{
    static const QRegularExpression digits(QStringLiteral(R"((\d+(?:\.\d+)*))"));
    const QString name = QFileInfo(home).fileName();
    const QRegularExpressionMatch match = digits.match(name);
    return match.hasMatch() ? match.captured(1) : QString();
}

void addHome(QVector<JavaInstallation>& installations, QSet<QString>& seen, const QString& candidate,
             const QString& fallbackVersion = {})
{
    const QString normalized = normalizedJavaHome(candidate);
    if (normalized.isEmpty()) {
        return;
    }

    const QFileInfo homeInfo(normalized);
    const QString canonical = homeInfo.canonicalFilePath();
    if (canonical.isEmpty() || seen.contains(canonical)) {
        return;
    }

    const QString executable = javaExecutableIn(canonical);
    const QFileInfo executableInfo(executable);
    if (!executableInfo.isFile() || !executableInfo.isExecutable()) {
        return;
    }

    QString version = releaseField(canonical, QStringLiteral("JAVA_VERSION"));
    if (version.isEmpty()) {
        version = versionFromPath(canonical);
    }
    if (version.isEmpty()) {
        version = fallbackVersion;
    }
    if (version.isEmpty()) {
        version = homeInfo.fileName();
    }

    seen.insert(canonical);
    installations.append(JavaInstallation{version, releaseField(canonical, QStringLiteral("IMPLEMENTOR")), canonical,
                                          QDir::cleanPath(executableInfo.absoluteFilePath())});
}

void scanDirectory(QVector<JavaInstallation>& installations, QSet<QString>& seen, const QString& root,
                   const QString& suffix = {})
{
    const QFileInfoList entries = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& entry : entries) {
        addHome(installations, seen, entry.absoluteFilePath() + suffix, entry.fileName());
    }
}

void scanPrefixedDirectory(QVector<JavaInstallation>& installations, QSet<QString>& seen, const QString& root,
                           const QString& prefix, const QString& suffix)
{
    const QFileInfoList entries = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& entry : entries) {
        if (entry.fileName().startsWith(prefix, Qt::CaseInsensitive)) {
            addHome(installations, seen, entry.absoluteFilePath() + suffix, entry.fileName());
        }
    }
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

} // namespace

QString normalizedJavaHome(const QString& path)
{
    if (path.trimmed().isEmpty()) {
        return {};
    }

    const QFileInfo info(path);
    if (info.isFile()) {
        const QString canonical = info.canonicalFilePath();
        if (canonical.isEmpty()) {
            return {};
        }
        const QFileInfo canonicalInfo(canonical);
        if (canonicalInfo.fileName().compare(javaExecutableName(), Qt::CaseInsensitive) != 0) {
            return {};
        }
        const QDir bin = canonicalInfo.absoluteDir();
        if (bin.dirName().compare(QStringLiteral("bin"), Qt::CaseInsensitive) != 0) {
            return {};
        }
        const QString home = QDir::cleanPath(bin.absoluteFilePath(QStringLiteral("..")));
        return QFileInfo(home).isDir() ? home : QString();
    }
    if (!info.isDir()) {
        return {};
    }

    const QDir directory(path);
    if (QFileInfo(javaExecutableIn(directory.absolutePath())).isFile()) {
        return QDir::cleanPath(directory.absolutePath());
    }
    // The user may have picked <jdk>/bin instead of the JDK home.
    if (QFileInfo(directory.filePath(javaExecutableName())).isFile()) {
        return QDir::cleanPath(directory.absoluteFilePath(QStringLiteral("..")));
    }
    return {};
}

QVector<JavaInstallation> detectJavaInstallations(const QString& homeDirectory)
{
    QVector<JavaInstallation> installations;
    QSet<QString> seen;

    addHome(installations, seen, qEnvironmentVariable("JAVA_HOME"), QStringLiteral("system"));

    const QString java = QStandardPaths::findExecutable(QStringLiteral("java"));
    if (!java.isEmpty()) {
        addHome(installations, seen, java, QStringLiteral("system"));
    }

    scanDirectory(installations, seen, homeDirectory + QStringLiteral("/.sdkman/candidates/java"));
    scanDirectory(installations, seen, homeDirectory + QStringLiteral("/.jenv/versions"));
    scanDirectory(installations, seen, homeDirectory + QStringLiteral("/.asdf/installs/java"));
    scanDirectory(installations, seen, homeDirectory + QStringLiteral("/.local/share/mise/installs/java"));
    scanDirectory(installations, seen, homeDirectory + QStringLiteral("/.jdks"));
    scanDirectory(installations, seen, homeDirectory + QStringLiteral("/.gradle/jdks"));
    scanDirectory(installations, seen, homeDirectory + QStringLiteral("/Library/Java/JavaVirtualMachines"),
                  QStringLiteral("/Contents/Home"));

    scanDirectory(installations, seen, QStringLiteral("/Library/Java/JavaVirtualMachines"),
                  QStringLiteral("/Contents/Home"));
    scanDirectory(installations, seen, QStringLiteral("/usr/lib/jvm"));
    scanDirectory(installations, seen, QStringLiteral("/usr/lib64/jvm"));
    scanDirectory(installations, seen, QStringLiteral("/usr/java"));
    scanDirectory(installations, seen, QStringLiteral("/usr/local/java"));
    scanDirectory(installations, seen, QStringLiteral("/opt/java"));
    scanDirectory(installations, seen, QStringLiteral("/opt/jdks"));
    scanDirectory(installations, seen, QStringLiteral("/opt/jdk"));

    for (const QString& root : {QStringLiteral("/opt/homebrew/opt"), QStringLiteral("/home/linuxbrew/.linuxbrew/opt"),
                                QStringLiteral("/usr/local/opt")}) {
        scanPrefixedDirectory(installations, seen, root, QStringLiteral("openjdk"),
                              QStringLiteral("/libexec/openjdk.jdk/Contents/Home"));
    }

    for (const char* variable : {"ProgramFiles", "ProgramFiles(x86)", "ProgramW6432"}) {
        const QString programs = qEnvironmentVariable(variable);
        if (programs.isEmpty()) {
            continue;
        }
        for (const QString& vendor :
             {QStringLiteral("Java"), QStringLiteral("Eclipse Adoptium"), QStringLiteral("Eclipse Foundation"),
              QStringLiteral("AdoptOpenJDK"), QStringLiteral("Microsoft"), QStringLiteral("Zulu"),
              QStringLiteral("BellSoft"), QStringLiteral("Amazon Corretto"), QStringLiteral("JetBrains")}) {
            scanDirectory(installations, seen, programs + QLatin1Char('/') + vendor);
        }
    }

    std::stable_sort(installations.begin(), installations.end(),
                     [](const JavaInstallation& left, const JavaInstallation& right) {
                         return versionRank(left.version) > versionRank(right.version);
                     });
    return installations;
}

} // namespace loom
