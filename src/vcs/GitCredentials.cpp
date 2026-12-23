// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitCredentials.h"

#include <QDir>
#include <QFileInfo>
#include <QUrl>

#include <cstdio>

namespace loom {

namespace {

QString credentialLine(const QString& value)
{
    QString sanitized = value;
    sanitized.remove(QLatin1Char('\r'));
    sanitized.remove(QLatin1Char('\n'));
    sanitized.remove(QLatin1Char('\0'));
    return sanitized;
}

} // namespace

bool isHttpGitUrl(const QString& url)
{
    const QString trimmed = url.trimmed().toLower();
    return trimmed.startsWith(QStringLiteral("http://")) || trimmed.startsWith(QStringLiteral("https://"));
}

QString normalizeProjectRoot(const QString& root)
{
    const QString trimmed = root.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    const QFileInfo info(trimmed);
    const QString canonical = info.canonicalFilePath();
    if (!canonical.isEmpty()) {
        return canonical;
    }

    const QString parent = QFileInfo(info.absolutePath()).canonicalFilePath();
    if (!parent.isEmpty()) {
        return QDir(parent).filePath(info.fileName());
    }
    return QDir::cleanPath(info.absoluteFilePath());
}

GitCredentials storedGitCredentials(const Settings& settings, const QString& projectRoot)
{
    if (projectRoot.trimmed().isEmpty()) {
        return {};
    }

    const auto normalized = settings.projectGitCredentials.constFind(normalizeProjectRoot(projectRoot));
    if (normalized != settings.projectGitCredentials.cend()) {
        return normalized.value();
    }
    return settings.projectGitCredentials.value(projectRoot);
}

void storeGitCredentials(Settings& settings, const QString& projectRoot, const GitCredentials& credentials)
{
    const QString key = normalizeProjectRoot(projectRoot);
    if (key.isEmpty()) {
        return;
    }

    if (credentials.isValid()) {
        settings.projectGitCredentials.insert(
            key, GitCredentials{credentials.username.trimmed(), credentialLine(credentials.password)});
    } else {
        settings.projectGitCredentials.remove(key);
    }
}

QString gitCredentialUsernameFromUrl(const QString& url)
{
    if (!isHttpGitUrl(url)) {
        return {};
    }
    const QUrl parsed(url.trimmed());
    return parsed.userName(QUrl::FullyDecoded);
}

QByteArray gitCredentialHelperResponse(const QString& operation, const GitCredentials& credentials)
{
    if (operation != QStringLiteral("get") || !credentials.isValid()) {
        return {};
    }

    const QString username = credentialLine(credentials.username.trimmed());
    const QString password = credentialLine(credentials.password);
    if (username.isEmpty() || password.isEmpty()) {
        return {};
    }

    return QStringLiteral("username=%1\npassword=%2\n").arg(username, password).toUtf8();
}

int runGitCredentialHelper(int argc, char* argv[])
{
    // Git writes the request to stdin before waiting for the reply. Drain it
    // so the parent never blocks on a full pipe if it writes a large request.
    char buffer[4096];
    while (std::fread(buffer, 1, sizeof(buffer), stdin) > 0) {
    }

    const QString operation = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    const GitCredentials credentials{qEnvironmentVariable("LOOM_GIT_CREDENTIAL_USERNAME"),
                                     qEnvironmentVariable("LOOM_GIT_CREDENTIAL_PASSWORD")};
    const QByteArray response = gitCredentialHelperResponse(operation, credentials);
    if (!response.isEmpty()) {
        std::fwrite(response.constData(), 1, size_t(response.size()), stdout);
        std::fflush(stdout);
    }
    return 0;
}

bool isGitAuthenticationError(const QByteArray& error)
{
    const QString text = QString::fromUtf8(error).toLower();
    static const QStringList markers{
        QStringLiteral("authentication failed"),     QStringLiteral("could not read username"),
        QStringLiteral("could not read password"),   QStringLiteral("terminal prompts disabled"),
        QStringLiteral("http basic: access denied"), QStringLiteral("invalid username or password"),
        QStringLiteral("returned error: 401"),       QStringLiteral("returned error: 403"),
        QStringLiteral("401 unauthorized"),          QStringLiteral("403 forbidden"),
        QStringLiteral("unable to get password"),
    };
    for (const QString& marker : markers) {
        if (text.contains(marker)) {
            return true;
        }
    }
    return false;
}

} // namespace loom
