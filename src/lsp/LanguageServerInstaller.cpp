// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "lsp/LanguageServerInstaller.h"

#include "lsp/ArchiveExtractor.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrl>

namespace loom {

namespace {

QStringList extraSearchDirectories()
{
    QStringList directories;
    const QString home = QDir::homePath();
    directories << QDir(home).filePath(QStringLiteral(".local/bin"));
    directories << QDir(home).filePath(QStringLiteral(".npm-global/bin"));
    directories << QDir(home).filePath(QStringLiteral(".local/share/pnpm"));
#ifdef Q_OS_WIN
    const QString appData = qEnvironmentVariable("APPDATA");
    if (!appData.isEmpty()) {
        directories << QDir(appData).filePath(QStringLiteral("npm"));
        directories << QDir(appData).filePath(QStringLiteral("Python/Scripts"));
    }
#endif
    return directories;
}

} // namespace

LanguageServerInstaller::LanguageServerInstaller(QObject* parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this)), m_process(new QProcess(this))
{
    m_process->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_process, &QProcess::readyReadStandardOutput, this,
            [this] { emit output(QString::fromLocal8Bit(m_process->readAllStandardOutput())); });

    connect(m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        if (m_languageId.isEmpty()) {
            return;
        }
        if (status != QProcess::NormalExit || exitCode != 0) {
            finish(false, tr("The install command failed (exit code %1).").arg(exitCode));
            return;
        }

        ++m_stepIndex;
        if (m_stepIndex < m_steps.size()) {
            startNextStep();
            return;
        }

        const QString executable = managedExecutable(m_languageId);
        finish(true, executable.isEmpty() ? tr("Installed, but the server executable was not found.")
                                          : tr("Installed: %1. Reopen the file to start the server.").arg(executable));
    });

    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && !m_languageId.isEmpty()) {
            finish(false, tr("Could not start the install command."));
        }
    });
}

LanguageServerInstaller::~LanguageServerInstaller()
{
    if (m_reply) {
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->terminate();
        if (!m_process->waitForFinished(1000)) {
            m_process->kill();
            m_process->waitForFinished(1000);
        }
    }
}

QVector<LanguageServerInstaller::Target> LanguageServerInstaller::targets()
{
    return {
        {QStringLiteral("python"), tr("Python"), QStringLiteral("basedpyright")},
        {QStringLiteral("javascript"), tr("JavaScript / TypeScript"),
         QStringLiteral("@vtsls/language-server + typescript")},
        {QStringLiteral("java"), tr("Java"), QStringLiteral("jdtls"), false},
    };
}

QString LanguageServerInstaller::installRoot()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("language-servers"));
}

QString LanguageServerInstaller::runtimeDirectory()
{
    return QDir(installRoot()).filePath(QStringLiteral("node-runtime"));
}

QString LanguageServerInstaller::runtimeNodeExecutable()
{
#ifdef Q_OS_WIN
    return QDir(runtimeDirectory()).filePath(QStringLiteral("node.exe"));
#else
    return QDir(runtimeDirectory()).filePath(QStringLiteral("bin/node"));
#endif
}

QString LanguageServerInstaller::runtimeNpmCli()
{
#ifdef Q_OS_WIN
    return QDir(runtimeDirectory()).filePath(QStringLiteral("node_modules/npm/bin/npm-cli.js"));
#else
    return QDir(runtimeDirectory()).filePath(QStringLiteral("lib/node_modules/npm/bin/npm-cli.js"));
#endif
}

QString LanguageServerInstaller::runtimeBinDirectory() { return QFileInfo(runtimeNodeExecutable()).absolutePath(); }

QString LanguageServerInstaller::managedExecutable(const QString& languageId)
{
    QStringList candidates;
    if (languageId == QStringLiteral("python")) {
#ifdef Q_OS_WIN
        candidates << QDir(nodeBinDirectory()).filePath(QStringLiteral("basedpyright-langserver.cmd"));
        candidates << QDir(nodeBinDirectory()).filePath(QStringLiteral("pyright-langserver.cmd"));
#else
        candidates << QDir(nodeBinDirectory()).filePath(QStringLiteral("basedpyright-langserver"));
        candidates << QDir(nodeBinDirectory()).filePath(QStringLiteral("pyright-langserver"));
#endif
    } else if (languageId == QStringLiteral("javascript") || languageId == QStringLiteral("typescript")) {
        // vtsls serves both JavaScript and TypeScript, and .ts files are mapped
        // to the "typescript" language id.
        candidates << nodeServerExecutable();
    }

    for (const QString& candidate : candidates) {
        if (QFileInfo(candidate).isExecutable()) {
            return candidate;
        }
    }
    return {};
}

QString LanguageServerInstaller::detectedExecutable(const QString& languageId)
{
    const QString managed = managedExecutable(languageId);
    if (!managed.isEmpty()) {
        return managed;
    }

    for (const QString& candidate : executableCandidates(languageId)) {
        const QString fromPath = QStandardPaths::findExecutable(candidate);
        if (!fromPath.isEmpty()) {
            return fromPath;
        }
        for (const QString& directory : extraSearchDirectories()) {
            const QString local = QDir(directory).filePath(candidate);
            if (QFileInfo(local).isExecutable()) {
                return local;
            }
        }
    }

    return {};
}

QStringList LanguageServerInstaller::executableCandidates(const QString& languageId)
{
    if (languageId == QStringLiteral("python")) {
        return {QStringLiteral("basedpyright-langserver"), QStringLiteral("pyright-langserver"), QStringLiteral("ty")};
    }
    if (languageId == QStringLiteral("java")) {
        return {QStringLiteral("jdtls")};
    }
    return {QStringLiteral("vtsls"), QStringLiteral("typescript-language-server")};
}

QString LanguageServerInstaller::nodeDirectory() { return QDir(installRoot()).filePath(QStringLiteral("node")); }

QString LanguageServerInstaller::nodeBinDirectory()
{
    return QDir(nodeDirectory()).filePath(QStringLiteral("node_modules/.bin"));
}

QString LanguageServerInstaller::nodeServerExecutable()
{
#ifdef Q_OS_WIN
    return QDir(nodeBinDirectory()).filePath(QStringLiteral("vtsls.cmd"));
#else
    return QDir(nodeBinDirectory()).filePath(QStringLiteral("vtsls"));
#endif
}

QString LanguageServerInstaller::platformFileKey()
{
    const QString architecture = QSysInfo::currentCpuArchitecture();
#ifdef Q_OS_WIN
    if (architecture == QStringLiteral("arm64")) {
        return QStringLiteral("win-arm64-zip");
    }
    return QStringLiteral("win-x64-zip");
#elif defined(Q_OS_MACOS)
    if (architecture == QStringLiteral("arm64")) {
        return QStringLiteral("osx-arm64-tar");
    }
    return QStringLiteral("osx-x64-tar");
#else
    if (architecture == QStringLiteral("arm64")) {
        return QStringLiteral("linux-arm64");
    }
    if (architecture == QStringLiteral("arm")) {
        return QStringLiteral("linux-armv7l");
    }
    if (architecture == QStringLiteral("ppc64")) {
        return QStringLiteral("linux-ppc64le");
    }
    if (architecture == QStringLiteral("s390x")) {
        return QStringLiteral("linux-s390x");
    }
    return QStringLiteral("linux-x64");
#endif
}

QString LanguageServerInstaller::platformBinaryKey()
{
    const QString key = platformFileKey();
    if (key == QStringLiteral("win-x64-zip")) {
        return QStringLiteral("win-x64");
    }
    if (key == QStringLiteral("win-arm64-zip")) {
        return QStringLiteral("win-arm64");
    }
    if (key == QStringLiteral("osx-arm64-tar")) {
        return QStringLiteral("darwin-arm64");
    }
    if (key == QStringLiteral("osx-x64-tar")) {
        return QStringLiteral("darwin-x64");
    }
    return key;
}

bool LanguageServerInstaller::platformUsesZip()
{
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

bool LanguageServerInstaller::isRunning() const { return !m_languageId.isEmpty(); }

void LanguageServerInstaller::install(const QString& languageId)
{
    if (isRunning()) {
        return;
    }

    m_languageId = languageId;
    m_stepIndex = 0;
    m_steps = buildSteps(languageId);
    if (m_steps.isEmpty()) {
        finish(false, tr("No installer is available for this language."));
        return;
    }

    if (!QFileInfo(runtimeNodeExecutable()).isExecutable() || !QFileInfo(runtimeNpmCli()).exists()) {
        m_phase = Phase::FetchingIndex;
        emit output(tr("Downloading a portable Node.js runtime...\n"));
        startDownload(QStringLiteral("https://nodejs.org/dist/index.json"));
        return;
    }

    startPackageInstall();
}

QVector<LanguageServerInstaller::Step> LanguageServerInstaller::buildSteps(const QString& languageId) const
{
    QVector<Step> steps;
    const QString node = runtimeNodeExecutable();
    const QString npm = runtimeNpmCli();

    if (languageId == QStringLiteral("python")) {
        steps.append({node,
                      {npm, QStringLiteral("install"), QStringLiteral("--no-audit"), QStringLiteral("--no-fund"),
                       QStringLiteral("--prefix"), nodeDirectory(), QStringLiteral("basedpyright")}});
    } else if (languageId == QStringLiteral("javascript")) {
        steps.append({node,
                      {npm, QStringLiteral("install"), QStringLiteral("--no-audit"), QStringLiteral("--no-fund"),
                       QStringLiteral("--prefix"), nodeDirectory(), QStringLiteral("@vtsls/language-server"),
                       QStringLiteral("typescript")}});
    }

    return steps;
}

void LanguageServerInstaller::startDownload(const QString& url)
{
    if (m_reply) {
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }

    m_download.clear();
    m_lastProgress = -1;

    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Loom"));

    m_reply = m_network->get(request);

    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        if (m_reply) {
            m_download.append(m_reply->readAll());
        }
    });

    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (total <= 0) {
            return;
        }
        const int percent = static_cast<int>(received * 100 / total);
        if (percent / 10 == m_lastProgress / 10) {
            return;
        }
        m_lastProgress = percent;
        emit output(tr("Downloaded %1% (%2 MB / %3 MB)\n")
                        .arg(percent)
                        .arg(received / 1048576.0, 0, 'f', 1)
                        .arg(total / 1048576.0, 0, 'f', 1));
    });

    connect(m_reply, &QNetworkReply::finished, this, &LanguageServerInstaller::handleDownloadFinished);
}

void LanguageServerInstaller::handleDownloadFinished()
{
    QNetworkReply* reply = m_reply;
    if (!reply) {
        return;
    }
    m_reply = nullptr;

    const QNetworkReply::NetworkError error = reply->error();
    const QString errorString = reply->errorString();
    m_download.append(reply->readAll());
    reply->deleteLater();

    if (error != QNetworkReply::NoError) {
        finish(false, tr("Download failed: %1").arg(errorString));
        return;
    }

    if (m_phase == Phase::FetchingIndex) {
        const QJsonArray releases = QJsonDocument::fromJson(m_download).array();
        m_download.clear();

        QString version;
        for (const QJsonValue& value : releases) {
            const QJsonObject release = value.toObject();
            const QJsonValue lts = release.value(QStringLiteral("lts"));
            if (!lts.isString() && !(lts.isBool() && lts.toBool())) {
                continue;
            }
            if (!release.value(QStringLiteral("files")).toArray().contains(platformFileKey())) {
                continue;
            }
            version = release.value(QStringLiteral("version")).toString();
            break;
        }

        if (version.isEmpty()) {
            finish(false, tr("Could not find a Node.js release for this platform."));
            return;
        }

        m_phase = Phase::DownloadingRuntime;
        const QString archive = QStringLiteral("node-%1-%2.%3")
                                    .arg(version, platformBinaryKey(),
                                         platformUsesZip() ? QStringLiteral("zip") : QStringLiteral("tar.gz"));
        emit output(tr("Downloading Node.js %1...\n").arg(version));
        startDownload(QStringLiteral("https://nodejs.org/dist/%1/%2").arg(version, archive));
        return;
    }

    if (m_phase == Phase::DownloadingRuntime) {
        QDir(runtimeDirectory()).removeRecursively();
        QDir().mkpath(runtimeDirectory());

        QString extractError;
        const bool extracted = platformUsesZip() ? archive::extractZip(m_download, runtimeDirectory(), &extractError)
                                                 : archive::extractTarGz(m_download, runtimeDirectory(), &extractError);
        m_download.clear();

        if (!extracted) {
            finish(false, tr("Could not extract Node.js: %1").arg(extractError));
            return;
        }
        if (!QFileInfo(runtimeNodeExecutable()).isExecutable()) {
            finish(false, tr("The downloaded Node.js runtime is incomplete."));
            return;
        }

        startPackageInstall();
    }
}

void LanguageServerInstaller::startPackageInstall()
{
    m_phase = Phase::Idle;
    m_stepIndex = 0;
    emit output(tr("Installing language server packages...\n"));
    startNextStep();
}

void LanguageServerInstaller::startNextStep()
{
    const Step step = m_steps.at(m_stepIndex);
    emit output(QStringLiteral("\n$ %1 %2\n").arg(step.program, step.arguments.join(QLatin1Char(' '))));

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const QString nodeBin = QFileInfo(runtimeNodeExecutable()).absolutePath();
    const QString path = environment.value(QStringLiteral("PATH"));
    environment.insert(QStringLiteral("PATH"), nodeBin + QDir::listSeparator() + path);
    m_process->setProcessEnvironment(environment);

    m_process->setProgram(step.program);
    m_process->setArguments(step.arguments);
    m_process->start();
}

void LanguageServerInstaller::finish(bool success, const QString& message)
{
    if (m_reply) {
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }

    const QString languageId = m_languageId;
    m_languageId.clear();
    m_steps.clear();
    m_stepIndex = 0;
    m_phase = Phase::Idle;
    m_download.clear();
    emit finished(languageId, success, message);
}

} // namespace loom
