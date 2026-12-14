// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "core/EditorTypes.h"

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QSet>
#include <QStringList>

#include <functional>

namespace loom {

class JsonRpcTransport;

struct LspServerConfig
{
    QString languageId;
    QString displayName;
    QString program;
    QStringList arguments;
    QStringList extraSearchPaths;
    QString pythonInterpreter;
    QString rootPath;
};

class LspClient : public QObject
{
    Q_OBJECT

public:
    explicit LspClient(LspServerConfig config, QObject* parent = nullptr);
    ~LspClient() override;

    bool start(QString* errorMessage);
    bool isReady() const;
    const LspServerConfig& config() const;

    void openDocument(const QString& path, const QString& text, const QString& languageId = QString());
    void changeDocument(const QString& path, const QString& text);
    void saveDocument(const QString& path, const QString& text);
    void closeDocument(const QString& path);

    void requestCompletion(const QString& path, int line, int character);
    void requestDefinition(const QString& path, int line, int character);
    void requestImplementation(const QString& path, int line, int character);
    void requestHover(const QString& path, int line, int character);
    void requestDocumentSymbols(const QString& path);
    void requestWorkspaceSymbols(const QString& query);
    void requestCodeActions(const QString& path, int line, int character);
    void requestFormatting(const QString& path);
    void requestReferences(const QString& path, int line, int character);
    void requestRename(const QString& path, int line, int character, const QString& newName);

    void shutdown();

signals:
    void initialized(bool success, const QString& message);
    void diagnosticsReady(const QString& path, const QVector<Diagnostic>& diagnostics);
    void completionReady(const QString& path, const QVector<CompletionItem>& items);
    void definitionReady(const QString& path, int line, int character);
    void implementationReady(const QString& path, const QVector<SourceLocation>& locations);
    void hoverReady(const QString& path, const QString& text, int startLine, int startColumn, int endLine,
                    int endColumn);
    void documentSymbolsReady(const QString& path, const QVector<DocumentSymbol>& symbols);
    void workspaceSymbolsReady(const QVector<WorkspaceSymbol>& symbols);
    void codeActionsReady(const QString& path, const QVector<CodeAction>& actions);
    void formattingReady(const QString& path, const WorkspaceEdit& edit);
    void referencesReady(const QString& path, const QVector<SourceLocation>& locations);
    void renameReady(const QString& path, const WorkspaceEdit& edit);
    void stateChanged(const QString& state);
    void logMessage(const QString& message);

private:
    using ResponseHandler = std::function<void(const QJsonValue& result, const QJsonObject& error)>;

    int sendRequest(const QString& method, const QJsonObject& params, ResponseHandler handler);
    int sendCancellableRequest(const QString& key, const QString& method, const QJsonObject& params,
                               ResponseHandler handler);
    void sendNotification(const QString& method, const QJsonObject& params);
    void onMessage(const QJsonObject& message);
    void onTransportStarted();
    void handleServerRequest(const QJsonObject& message);
    void handleNotification(const QString& method, const QJsonObject& params);
    void flushPendingOpens();
    void applyCompletionResult(const QString& path, const QJsonValue& result);
    void applyDefinitionResult(const QJsonValue& result);
    QString hoverText(const QJsonValue& contents) const;
    QString symbolKindName(int kind) const;
    QVector<DocumentSymbol> parseDocumentSymbols(const QJsonArray& array) const;
    WorkspaceEdit parseWorkspaceEdit(const QJsonObject& edit) const;
    QVector<TextEdit> parseTextEdits(const QJsonArray& edits) const;
    QVector<SourceLocation> parseLocations(const QJsonValue& result) const;
    QJsonObject clientCapabilities() const;
    QJsonObject positionParams(const QString& path, int line, int character) const;
    void replyToServer(const QJsonValue& id, const QJsonValue& result);

    struct PendingOpen
    {
        QString text;
        QString languageId;
    };

    LspServerConfig m_config;
    JsonRpcTransport* m_transport = nullptr;
    QHash<int, ResponseHandler> m_pending;
    QHash<QString, int> m_lastRequestByKey;
    QHash<QString, PendingOpen> m_pendingOpens;
    QHash<QString, QString> m_lastSentText;
    QHash<QString, int> m_versions;
    QSet<QString> m_opened;
    int m_nextId = 1;
    bool m_ready = false;
};

} // namespace loom
