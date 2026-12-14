// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "core/EditorTypes.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>

class QTimer;

namespace loom {

class LspClient;

class LspManager : public QObject
{
    Q_OBJECT

public:
    explicit LspManager(QObject* parent = nullptr);
    ~LspManager() override;

    void setWorkspaceRoot(const QString& root);

    void documentOpened(const QString& path, const QString& text);
    void documentChanged(const QString& path, const QString& text);
    void documentSaved(const QString& path, const QString& text);
    void documentClosed(const QString& path);

    void requestCompletion(const QString& path, int line, int character);
    void requestDefinition(const QString& path, int line, int character);
    void requestImplementation(const QString& path, int line, int character);
    void requestHover(const QString& path, int line, int character);
    void requestDocumentSymbols(const QString& path);
    void requestWorkspaceSymbols(const QString& path, const QString& query);
    void requestCodeActions(const QString& path, int line, int character);
    void requestFormatting(const QString& path);
    void requestReferences(const QString& path, int line, int character);
    void requestRename(const QString& path, int line, int character, const QString& newName);

    void restartLanguage(const QString& languageId);
    void setLanguageEnabled(const QString& languageId, bool enabled);

    // Language ids served by the same language server. vtsls serves both
    // JavaScript and TypeScript, so enabling or disabling one affects both.
    static QStringList serverLanguageIds(const QString& languageId);

    QStringList activeLanguages() const;
    QString statusForPath(const QString& path) const;
    bool isServerMissing(const QString& path) const;

    // True when a client is actually serving documents for this path. Used to
    // let external language servers take over features that Loom also
    // implements natively (currently Java navigation).
    bool isLanguageServerActive(const QString& path) const;

signals:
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
    void statusChanged(const QString& path, const QString& status);
    void languageServerMissing(const QString& path, const QString& languageId, const QStringList& candidates);
    void logMessage(const QString& message);

private:
    struct DocumentBinding
    {
        QString clientKey;
        QString languageId;
        QString text;
    };

    QString clientKey(const QString& languageId, const QString& rootPath) const;
    QString projectRootFor(const QString& path, const QString& languageId) const;
    QStringList serverCandidates(const QString& languageId) const;
    QString findServer(const QString& languageId, const QString& rootPath) const;
    LspClient* ensureClient(const QString& path, const QString& languageId);
    void connectClient(LspClient* client);
    void updateStatus(const QString& path, const QString& status);

    QHash<QString, LspClient*> m_clients;
    QHash<QString, DocumentBinding> m_documents;
    QHash<QString, int> m_clientDocumentCounts;
    QHash<QString, QString> m_status;
    QSet<QString> m_missingServers;
    QString m_workspaceRoot;
};

} // namespace loom
