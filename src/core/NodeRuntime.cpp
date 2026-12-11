// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/NodeRuntime.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QVersionNumber>

#include <algorithm>

namespace loom {
namespace {

QString nodeExecutableName()
{
#ifdef Q_OS_WIN
    return QStringLiteral("node.exe");
#else
    return QStringLiteral("node");
#endif
}

void addInstallation(QVector<NodeInstallation>& installations, const QString& executable,
                     const QString& fallbackVersion)
{
    const QFileInfo info(executable);
    if (!info.isFile() || !info.isExecutable()) {
        return;
    }

    const QString canonical = info.canonicalFilePath();
    for (const NodeInstallation& existing : installations) {
        if (existing.executable == canonical) {
            return;
        }
    }

    QString version = fallbackVersion;
    for (const QString& part : canonical.split(QLatin1Char('/'))) {
        if (part.size() > 1 && (part.at(0) == QLatin1Char('v') || part.at(0) == QLatin1Char('V')) &&
            part.at(1).isDigit()) {
            version = part;
            break;
        }
    }

    installations.append(NodeInstallation{version, canonical});
}

void scanVersionManager(QVector<NodeInstallation>& installations, const QString& root, const QString& suffix)
{
    const QFileInfoList entries = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& entry : entries) {
        addInstallation(installations, entry.absoluteFilePath() + suffix, entry.fileName());
    }
}

int versionRank(const QString& version)
{
    QString text = version;
    if (!text.isEmpty() && (text.at(0) == QLatin1Char('v') || text.at(0) == QLatin1Char('V'))) {
        text.remove(0, 1);
    }
    if (text.isEmpty() || !text.at(0).isDigit()) {
        return -1;
    }
    const QVersionNumber number = QVersionNumber::fromString(text);
    return number.isNull() ? -1
                           : number.majorVersion() * 1000000 + number.minorVersion() * 1000 + number.microVersion();
}

} // namespace

QString nodeBinDirectory(const QString& nodeExecutable)
{
    if (nodeExecutable.isEmpty()) {
        return {};
    }
    return QFileInfo(nodeExecutable).absolutePath();
}

QVector<NodeInstallation> detectNodeInstallations(const QString& homeDirectory)
{
    QVector<NodeInstallation> installations;
    const QString node = nodeExecutableName();

    scanVersionManager(installations, homeDirectory + QStringLiteral("/.nvm/versions/node"),
                       QStringLiteral("/bin/") + node);
    scanVersionManager(installations, homeDirectory + QStringLiteral("/.fnm/node-versions"),
                       QStringLiteral("/installation/bin/") + node);
    scanVersionManager(installations, homeDirectory + QStringLiteral("/.local/share/fnm/node-versions"),
                       QStringLiteral("/installation/bin/") + node);
    scanVersionManager(installations, homeDirectory + QStringLiteral("/.asdf/installs/nodejs"),
                       QStringLiteral("/bin/") + node);
    scanVersionManager(installations, homeDirectory + QStringLiteral("/.nodenv/versions"),
                       QStringLiteral("/bin/") + node);
    scanVersionManager(installations, QStringLiteral("/usr/local/n/versions/node"), QStringLiteral("/bin/") + node);
    addInstallation(installations, homeDirectory + QStringLiteral("/.volta/bin/") + node, QStringLiteral("volta"));

    const QString systemNode = QStandardPaths::findExecutable(QStringLiteral("node"));
    if (!systemNode.isEmpty()) {
        addInstallation(installations, systemNode, QStringLiteral("system"));
    }

    std::sort(installations.begin(), installations.end(),
              [](const NodeInstallation& left, const NodeInstallation& right) {
                  return versionRank(left.version) > versionRank(right.version);
              });
    return installations;
}

} // namespace loom
