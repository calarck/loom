// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "lsp/LspManager.h"

#include "core/LanguageDetector.h"
#include "core/NodeRuntime.h"
#include "lsp/LanguageServerInstaller.h"
#include "lsp/LspClient.h"
#include "settings/Settings.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>

namespace loom {

LspManager::LspManager(QObject* parent) : QObject(parent) {}

LspManager::~LspManager()
{
    for (LspClient* client : m_clients) {
        client->shutdown();
    }
}

void LspManager::setWorkspaceRoot(const QString& root)
{
    m_workspaceRoot = QDir::cleanPath(QFileInfo(root).absoluteFilePath());
}

void LspManager::documentOpened(const QString& path, const QString& text)
{
    if (m_documents.contains(path)) {
        documentChanged(path, text);
        return;
    }

    const QString languageId = lspLanguageIdForPath(path);
    if (languageId.isEmpty()) {
        updateStatus(path, tr("LSP: off"));
        return;
    }

    const QStringList disabledLanguages = SettingsService::instance().settings().disabledLspLanguages;
    bool disabled = false;
    for (const QString& serverLanguage : serverLanguageIds(languageId)) {
        disabled = disabled || disabledLanguages.contains(serverLanguage);
    }
    if (disabled) {
        const QString rootPath = projectRootFor(path, languageId);
        const QString key = clientKey(languageId, rootPath);
        m_documents.insert(path, DocumentBinding{key, languageId, text});
        m_clientDocumentCounts[key] += 1;
        updateStatus(path, tr("LSP: off"));
        return;
    }

    // Java has a built-in navigation fallback, so only start a Java language
    // server when one is actually available (or explicitly configured). This
    // keeps plain Java projects free of a missing-jdtls notification.
    if (languageId == QStringLiteral("java")) {
        const QString rootPath = projectRootFor(path, languageId);
        const QString override = SettingsService::instance().settings().lspServerOverrides.value(languageId);
        if (override.isEmpty() && findServer(languageId, rootPath).isEmpty()) {
            const QString key = clientKey(languageId, rootPath);
            m_documents.insert(path, DocumentBinding{key, languageId, text});
            m_clientDocumentCounts[key] += 1;
            updateStatus(path, tr("LSP: off"));
            return;
        }
    }

    LspClient* client = ensureClient(path, languageId);
    if (!client) {
        return;
    }

    const QString rootPath = projectRootFor(path, languageId);
    const QString key = clientKey(languageId, rootPath);
    m_documents.insert(path, DocumentBinding{key, languageId, text});
    m_clientDocumentCounts[key] += 1;
    client->openDocument(path, text, languageId);
    updateStatus(path, client->isReady() ? tr("LSP: ready") : tr("LSP: starting"));
}

void LspManager::documentChanged(const QString& path, const QString& text)
{
    auto it = m_documents.find(path);
    if (it == m_documents.end()) {
        return;
    }

    it->text = text;
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->changeDocument(path, text);
    }
}

void LspManager::documentSaved(const QString& path, const QString& text)
{
    auto it = m_documents.find(path);
    if (it == m_documents.end()) {
        return;
    }
    it->text = text;
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->saveDocument(path, text);
    }
}

void LspManager::documentClosed(const QString& path)
{
    const bool wasMissing = m_missingServers.remove(path);
    auto it = m_documents.find(path);
    if (it == m_documents.end()) {
        if (wasMissing) {
            m_status.remove(path);
            emit statusChanged(path, tr("LSP: off"));
        }
        return;
    }

    const QString key = it->clientKey;
    if (LspClient* client = m_clients.value(key)) {
        client->closeDocument(path);
    }

    m_documents.erase(it);
    m_clientDocumentCounts[key] -= 1;
    if (m_clientDocumentCounts.value(key) <= 0) {
        m_clientDocumentCounts.remove(key);
        if (LspClient* client = m_clients.take(key)) {
            client->shutdown();
            QTimer::singleShot(2000, client, &QObject::deleteLater);
        }
    }

    m_status.remove(path);
    emit diagnosticsReady(path, {});
    emit statusChanged(path, tr("LSP: off"));
}

void LspManager::requestCompletion(const QString& path, int line, int character)
{
    const auto it = m_documents.constFind(path);
    if (it == m_documents.cend()) {
        return;
    }
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->requestCompletion(path, line, character);
    }
}

void LspManager::requestDefinition(const QString& path, int line, int character)
{
    const auto it = m_documents.constFind(path);
    if (it == m_documents.cend()) {
        return;
    }
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->requestDefinition(path, line, character);
    }
}

void LspManager::requestImplementation(const QString& path, int line, int character)
{
    const auto it = m_documents.constFind(path);
    if (it == m_documents.cend()) {
        return;
    }
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->requestImplementation(path, line, character);
    }
}

void LspManager::requestHover(const QString& path, int line, int character)
{
    const auto it = m_documents.constFind(path);
    if (it == m_documents.cend()) {
        return;
    }
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->requestHover(path, line, character);
    }
}

void LspManager::requestDocumentSymbols(const QString& path)
{
    const auto it = m_documents.constFind(path);
    if (it == m_documents.cend()) {
        return;
    }
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->requestDocumentSymbols(path);
    }
}

void LspManager::requestWorkspaceSymbols(const QString& path, const QString& query)
{
    const auto it = m_documents.constFind(path);
    if (it == m_documents.cend()) {
        return;
    }
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->requestWorkspaceSymbols(query);
    }
}

void LspManager::requestCodeActions(const QString& path, int line, int character)
{
    const auto it = m_documents.constFind(path);
    if (it == m_documents.cend()) {
        return;
    }
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->requestCodeActions(path, line, character);
    }
}

void LspManager::requestFormatting(const QString& path)
{
    const auto it = m_documents.constFind(path);
    if (it == m_documents.cend()) {
        return;
    }
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->requestFormatting(path);
    }
}

void LspManager::requestReferences(const QString& path, int line, int character)
{
    const auto it = m_documents.constFind(path);
    if (it == m_documents.cend()) {
        return;
    }
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->requestReferences(path, line, character);
    }
}

void LspManager::requestRename(const QString& path, int line, int character, const QString& newName)
{
    const auto it = m_documents.constFind(path);
    if (it == m_documents.cend()) {
        return;
    }
    if (LspClient* client = m_clients.value(it->clientKey)) {
        client->requestRename(path, line, character, newName);
    }
}

QStringList LspManager::serverLanguageIds(const QString& languageId)
{
    if (languageId == QStringLiteral("javascript") || languageId == QStringLiteral("typescript")) {
        return {QStringLiteral("javascript"), QStringLiteral("typescript")};
    }
    return {languageId};
}

void LspManager::restartLanguage(const QString& languageId)
{
    const QStringList languages = serverLanguageIds(languageId);
    QHash<QString, QString> documents;
    for (auto it = m_documents.begin(); it != m_documents.end();) {
        if (languages.contains(it->languageId)) {
            documents.insert(it.key(), it->text);
            it = m_documents.erase(it);
        } else {
            ++it;
        }
    }

    for (auto it = m_clients.begin(); it != m_clients.end();) {
        if (languages.contains(it.value()->config().languageId)) {
            LspClient* client = it.value();
            it = m_clients.erase(it);
            client->shutdown();
            QTimer::singleShot(2000, client, &QObject::deleteLater);
        } else {
            ++it;
        }
    }

    m_clientDocumentCounts.clear();
    for (auto it = m_documents.cbegin(); it != m_documents.cend(); ++it) {
        m_clientDocumentCounts[it->clientKey] += 1;
    }

    for (auto it = documents.cbegin(); it != documents.cend(); ++it) {
        documentOpened(it.key(), it.value());
    }
}

void LspManager::setLanguageEnabled(const QString& languageId, bool enabled)
{
    if (enabled) {
        restartLanguage(languageId);
        return;
    }

    const QStringList languages = serverLanguageIds(languageId);
    for (auto it = m_clients.begin(); it != m_clients.end();) {
        if (languages.contains(it.value()->config().languageId)) {
            LspClient* client = it.value();
            it = m_clients.erase(it);
            client->shutdown();
            QTimer::singleShot(2000, client, &QObject::deleteLater);
        } else {
            ++it;
        }
    }

    for (auto it = m_documents.cbegin(); it != m_documents.cend(); ++it) {
        if (languages.contains(it->languageId)) {
            updateStatus(it.key(), tr("LSP: off"));
        }
    }
}

QStringList LspManager::activeLanguages() const
{
    QStringList languages;
    for (const DocumentBinding& binding : m_documents) {
        if (!languages.contains(binding.languageId)) {
            languages.append(binding.languageId);
        }
    }
    return languages;
}

QString LspManager::statusForPath(const QString& path) const { return m_status.value(path, tr("LSP: off")); }

bool LspManager::isServerMissing(const QString& path) const { return m_missingServers.contains(path); }

bool LspManager::isLanguageServerActive(const QString& path) const
{
    const auto it = m_documents.constFind(path);
    return it != m_documents.cend() && m_clients.contains(it->clientKey);
}

QString LspManager::clientKey(const QString& languageId, const QString& rootPath) const
{
    // vtsls serves both JavaScript and TypeScript, so both language ids share
    // one client (and one server process) per project root.
    return serverLanguageIds(languageId).first() + QLatin1Char('|') + rootPath;
}

QString LspManager::projectRootFor(const QString& path, const QString& languageId) const
{
    const QStringList markers =
        languageId == QStringLiteral("python")
            ? QStringList{QStringLiteral("pyproject.toml"), QStringLiteral("setup.py"),
                          QStringLiteral("setup.cfg"),      QStringLiteral("requirements.txt"),
                          QStringLiteral("Pipfile"),        QStringLiteral("pyrightconfig.json"),
                          QStringLiteral("ruff.toml")}
        : languageId == QStringLiteral("java")
            ? QStringList{QStringLiteral("pom.xml"),
                          QStringLiteral("build.gradle"),
                          QStringLiteral("build.gradle.kts"),
                          QStringLiteral("settings.gradle"),
                          QStringLiteral("settings.gradle.kts"),
                          QStringLiteral(".project"),
                          QStringLiteral(".classpath"),
                          QStringLiteral("mvnw"),
                          QStringLiteral("gradlew")}
            : QStringList{QStringLiteral("package.json"), QStringLiteral("tsconfig.json"),
                          QStringLiteral("jsconfig.json")};

    QDir dir = QFileInfo(path).absoluteDir();
    const QString stop = m_workspaceRoot;

    while (true) {
        for (const QString& marker : markers) {
            if (QFileInfo::exists(dir.filePath(marker))) {
                return dir.absolutePath();
            }
        }

        if (!stop.isEmpty() && dir.absolutePath() == stop) {
            break;
        }
        if (!dir.cdUp()) {
            break;
        }
    }

    return stop.isEmpty() ? QFileInfo(path).absolutePath() : stop;
}

QStringList LspManager::serverCandidates(const QString& languageId) const
{
    return LanguageServerInstaller::executableCandidates(languageId);
}

QString LspManager::findServer(const QString& languageId, const QString& rootPath) const
{
    const QString override = SettingsService::instance().settings().lspServerOverrides.value(languageId);
    if (!override.isEmpty()) {
        if (QFileInfo(override).isExecutable()) {
            return override;
        }
        const QString fromPath = QStandardPaths::findExecutable(override);
        if (!fromPath.isEmpty()) {
            return fromPath;
        }
    }

    const QStringList candidates = serverCandidates(languageId);
    const QString managed = LanguageServerInstaller::managedExecutable(languageId);
    if (!managed.isEmpty()) {
        return managed;
    }

    const QStringList localDirectories{
        rootPath + QStringLiteral("/node_modules/.bin"),
        rootPath + QStringLiteral("/.venv/bin"),
        rootPath + QStringLiteral("/venv/bin"),
    };

    for (const QString& candidate : candidates) {
        const QString fromPath = QStandardPaths::findExecutable(candidate);
        if (!fromPath.isEmpty()) {
            return fromPath;
        }

        for (const QString& directory : localDirectories) {
            const QString local = QDir(directory).filePath(candidate);
            if (QFileInfo(local).isExecutable()) {
                return local;
            }
        }
    }

    return {};
}

LspClient* LspManager::ensureClient(const QString& path, const QString& languageId)
{
    const QString rootPath = projectRootFor(path, languageId);
    const QString key = clientKey(languageId, rootPath);
    const QString serverLanguage = serverLanguageIds(languageId).first();

    if (LspClient* existing = m_clients.value(key)) {
        return existing;
    }

    const QString program = findServer(serverLanguage, rootPath);
    if (program.isEmpty()) {
        const QStringList candidates = serverCandidates(serverLanguage);
        m_missingServers.insert(path);
        updateStatus(path, tr("LSP: missing %1").arg(candidates.value(0)));
        emit languageServerMissing(path, languageId, candidates);
        return nullptr;
    }

    LspServerConfig config;
    config.languageId = serverLanguage;
    config.displayName = QFileInfo(program).fileName();
    config.program = program;
    if (serverLanguage == QStringLiteral("java")) {
        // jdtls speaks stdio by default; --stdio is not a valid jdtls option.
        config.arguments = {};
    } else if (program.endsWith(QStringLiteral("ty"))) {
        config.arguments = QStringList{QStringLiteral("server")};
    } else {
        config.arguments = QStringList{QStringLiteral("--stdio")};
    }
    config.rootPath = rootPath;
    if (serverLanguage == QStringLiteral("python")) {
        config.pythonInterpreter =
            SettingsService::instance().settings().projectInterpreters.value(QFileInfo(rootPath).canonicalFilePath());
    }

    // Language servers installed by Loom are launched through their shebang
    // (#!/usr/bin/env node), so the bundled Node runtime has to be on PATH even
    // when the IDE itself was started from a desktop launcher.
    const QString managed = LanguageServerInstaller::managedExecutable(serverLanguage);
    if (!managed.isEmpty() && program == managed) {
        config.extraSearchPaths.append(LanguageServerInstaller::runtimeBinDirectory());
    }

    // A project-specific Node.js runtime takes precedence over the bundled one.
    const QString projectNode =
        projectNodeExecutable(SettingsService::instance().settings(), QFileInfo(rootPath).canonicalFilePath());
    if (!projectNode.isEmpty()) {
        config.extraSearchPaths.prepend(nodeBinDirectory(projectNode));
    }

    auto* client = new LspClient(config, this);
    connectClient(client);

    QString error;
    if (!client->start(&error)) {
        updateStatus(path, tr("LSP: %1").arg(error));
        client->deleteLater();
        return nullptr;
    }

    m_missingServers.remove(path);
    m_clients.insert(key, client);
    return client;
}

void LspManager::connectClient(LspClient* client)
{
    connect(client, &LspClient::diagnosticsReady, this,
            [this](const QString& path, const QVector<Diagnostic>& diagnostics) {
                if (m_documents.contains(path)) {
                    emit diagnosticsReady(path, diagnostics);
                }
            });
    connect(client, &LspClient::completionReady, this, &LspManager::completionReady);
    connect(client, &LspClient::definitionReady, this, &LspManager::definitionReady);
    connect(client, &LspClient::implementationReady, this, &LspManager::implementationReady);
    connect(client, &LspClient::hoverReady, this, &LspManager::hoverReady);
    connect(client, &LspClient::documentSymbolsReady, this, &LspManager::documentSymbolsReady);
    connect(client, &LspClient::workspaceSymbolsReady, this, &LspManager::workspaceSymbolsReady);
    connect(client, &LspClient::codeActionsReady, this, &LspManager::codeActionsReady);
    connect(client, &LspClient::formattingReady, this, &LspManager::formattingReady);
    connect(client, &LspClient::referencesReady, this, &LspManager::referencesReady);
    connect(client, &LspClient::renameReady, this, &LspManager::renameReady);
    connect(client, &LspClient::logMessage, this, &LspManager::logMessage);
    connect(client, &LspClient::stateChanged, this, [this, client](const QString& state) {
        for (auto it = m_documents.cbegin(); it != m_documents.cend(); ++it) {
            if (m_clients.value(it->clientKey) == client) {
                updateStatus(it.key(), tr("LSP: %1").arg(state));
            }
        }
    });
}

void LspManager::updateStatus(const QString& path, const QString& status)
{
    if (m_status.value(path) == status) {
        return;
    }
    m_status.insert(path, status);
    qDebug() << "LSP status" << path << status;
    emit statusChanged(path, status);
}

} // namespace loom
