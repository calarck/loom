// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "lsp/LspClient.h"

#include "lsp/JsonRpcTransport.h"
#include "lsp/Uri.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QTimer>

namespace {

// Heap limit for vtsls' TypeScript server. vtsls defaults to 3072 MB, which
// lets V8 grow lazily; 2 GB keeps a large Node project responsive without
// reserving as much.
constexpr int kTypeScriptServerMemoryMb = 2048;

QJsonObject lspPositionAt(const QString& text, int offset)
{
    offset = qBound(0, offset, text.size());

    int line = 0;
    int lineStart = 0;
    for (int i = 0; i < offset; ++i) {
        if (text.at(i) == QLatin1Char('\n')) {
            ++line;
            lineStart = i + 1;
        }
    }

    return QJsonObject{{QStringLiteral("line"), line}, {QStringLiteral("character"), offset - lineStart}};
}

int commonPrefixLength(const QString& left, const QString& right)
{
    const int limit = qMin(left.size(), right.size());
    int length = 0;
    while (length < limit && left.at(length) == right.at(length)) {
        ++length;
    }
    if (length > 0 && length < left.size() && left.at(length).isLowSurrogate()) {
        --length;
    }
    return length;
}

int commonSuffixLength(const QString& left, const QString& right, int prefix)
{
    const int limit = qMin(left.size() - prefix, right.size() - prefix);
    int length = 0;
    while (length < limit && left.at(left.size() - 1 - length) == right.at(right.size() - 1 - length)) {
        ++length;
    }
    return length;
}

QString documentationText(const QJsonValue& value)
{
    if (value.isString()) {
        return value.toString();
    }
    if (value.isObject()) {
        return value.toObject().value(QStringLiteral("value")).toString();
    }
    return {};
}

QString codeText(const QJsonValue& value)
{
    if (value.isString()) {
        return value.toString();
    }
    if (value.isDouble()) {
        return QString::number(value.toInt());
    }
    return {};
}

} // namespace

namespace loom {

LspClient::LspClient(LspServerConfig config, QObject* parent)
    : QObject(parent), m_config(std::move(config)), m_transport(new JsonRpcTransport(this))
{
    connect(m_transport, &JsonRpcTransport::started, this, &LspClient::onTransportStarted);
    connect(m_transport, &JsonRpcTransport::messageReceived, this, &LspClient::onMessage);
    connect(m_transport, &JsonRpcTransport::errorOccurred, this, &LspClient::logMessage);
    connect(m_transport, &JsonRpcTransport::finished, this, [this] {
        m_ready = false;
        emit stateChanged(QStringLiteral("stopped"));
    });
}

LspClient::~LspClient() = default;

bool LspClient::start(QString* errorMessage)
{
    emit stateChanged(QStringLiteral("starting"));
    m_transport->setExtraSearchPaths(m_config.extraSearchPaths);
    return m_transport->start(m_config.program, m_config.arguments, m_config.rootPath, errorMessage);
}

bool LspClient::isReady() const { return m_ready; }

const LspServerConfig& LspClient::config() const { return m_config; }

void LspClient::openDocument(const QString& path, const QString& text, const QString& languageId)
{
    if (m_opened.contains(path)) {
        changeDocument(path, text);
        return;
    }

    m_pendingOpens.insert(path, PendingOpen{text, languageId.isEmpty() ? m_config.languageId : languageId});
    if (m_ready) {
        flushPendingOpens();
    }
}

void LspClient::changeDocument(const QString& path, const QString& text)
{
    if (!m_opened.contains(path)) {
        m_pendingOpens.insert(path, PendingOpen{text, m_config.languageId});
        if (m_ready) {
            flushPendingOpens();
        }
        return;
    }

    const QString previous = m_lastSentText.value(path);
    const int prefix = commonPrefixLength(previous, text);
    const int suffix = commonSuffixLength(previous, text, prefix);
    const int oldEnd = previous.size() - suffix;
    const int newEnd = text.size() - suffix;

    if (prefix == oldEnd && prefix == newEnd) {
        return;
    }

    const QString inserted = text.mid(prefix, newEnd - prefix);
    const QJsonObject change{
        {QStringLiteral("range"), QJsonObject{{QStringLiteral("start"), lspPositionAt(previous, prefix)},
                                              {QStringLiteral("end"), lspPositionAt(previous, oldEnd)}}},
        {QStringLiteral("text"), inserted},
    };

    const int version = ++m_versions[path];
    sendNotification(QStringLiteral("textDocument/didChange"),
                     QJsonObject{
                         {QStringLiteral("textDocument"),
                          QJsonObject{{QStringLiteral("uri"), pathToUri(path)}, {QStringLiteral("version"), version}}},
                         {QStringLiteral("contentChanges"), QJsonArray{change}},
                     });
    m_lastSentText[path] = text;
}

void LspClient::saveDocument(const QString& path, const QString& text)
{
    changeDocument(path, text);
    if (!m_opened.contains(path)) {
        return;
    }

    sendNotification(
        QStringLiteral("textDocument/didSave"),
        QJsonObject{{QStringLiteral("textDocument"), QJsonObject{{QStringLiteral("uri"), pathToUri(path)}}}});
}

void LspClient::closeDocument(const QString& path)
{
    m_pendingOpens.remove(path);
    m_lastSentText.remove(path);
    m_versions.remove(path);

    if (m_opened.remove(path)) {
        sendNotification(
            QStringLiteral("textDocument/didClose"),
            QJsonObject{{QStringLiteral("textDocument"), QJsonObject{{QStringLiteral("uri"), pathToUri(path)}}}});
    }
}

void LspClient::requestCompletion(const QString& path, int line, int character)
{
    QJsonObject params = positionParams(path, line, character);
    params.insert(QStringLiteral("context"), QJsonObject{{QStringLiteral("triggerKind"), 1}});

    sendCancellableRequest(QStringLiteral("completion:") + path, QStringLiteral("textDocument/completion"), params,
                           [this, path](const QJsonValue& result, const QJsonObject& error) {
                               if (!error.isEmpty()) {
                                   emit logMessage(error.value(QStringLiteral("message")).toString());
                                   return;
                               }
                               applyCompletionResult(path, result);
                           });
}

void LspClient::requestDefinition(const QString& path, int line, int character)
{
    sendCancellableRequest(QStringLiteral("definition:") + path, QStringLiteral("textDocument/definition"),
                           positionParams(path, line, character),
                           [this](const QJsonValue& result, const QJsonObject& error) {
                               if (!error.isEmpty()) {
                                   emit logMessage(error.value(QStringLiteral("message")).toString());
                                   return;
                               }
                               applyDefinitionResult(result);
                           });
}

void LspClient::requestImplementation(const QString& path, int line, int character)
{
    sendCancellableRequest(QStringLiteral("implementation:") + path, QStringLiteral("textDocument/implementation"),
                           positionParams(path, line, character),
                           [this, path](const QJsonValue& result, const QJsonObject& error) {
                               if (!error.isEmpty()) {
                                   emit logMessage(error.value(QStringLiteral("message")).toString());
                                   return;
                               }
                               emit implementationReady(path, parseLocations(result));
                           });
}

void LspClient::requestHover(const QString& path, int line, int character)
{
    sendCancellableRequest(
        QStringLiteral("hover:") + path, QStringLiteral("textDocument/hover"), positionParams(path, line, character),
        [this, path](const QJsonValue& result, const QJsonObject& error) {
            if (!error.isEmpty()) {
                emit logMessage(error.value(QStringLiteral("message")).toString());
                return;
            }

            const QJsonObject object = result.toObject();
            const QJsonObject range = object.value(QStringLiteral("range")).toObject();
            const QJsonObject start = range.value(QStringLiteral("start")).toObject();
            const QJsonObject end = range.value(QStringLiteral("end")).toObject();
            emit hoverReady(path, hoverText(object.value(QStringLiteral("contents"))),
                            start.value(QStringLiteral("line")).toInt(),
                            start.value(QStringLiteral("character")).toInt(), end.value(QStringLiteral("line")).toInt(),
                            end.value(QStringLiteral("character")).toInt());
        });
}

void LspClient::requestDocumentSymbols(const QString& path)
{
    const QJsonObject params{
        {QStringLiteral("textDocument"), QJsonObject{{QStringLiteral("uri"), pathToUri(path)}}},
    };

    sendCancellableRequest(QStringLiteral("documentSymbols:") + path, QStringLiteral("textDocument/documentSymbol"),
                           params, [this, path](const QJsonValue& result, const QJsonObject& error) {
                               if (!error.isEmpty()) {
                                   emit logMessage(error.value(QStringLiteral("message")).toString());
                                   return;
                               }
                               emit documentSymbolsReady(path, parseDocumentSymbols(result.toArray()));
                           });
}

void LspClient::requestWorkspaceSymbols(const QString& query)
{
    sendRequest(
        QStringLiteral("workspace/symbol"), QJsonObject{{QStringLiteral("query"), query}},
        [this](const QJsonValue& result, const QJsonObject& error) {
            if (!error.isEmpty()) {
                emit logMessage(error.value(QStringLiteral("message")).toString());
                return;
            }

            QVector<WorkspaceSymbol> symbols;
            for (const QJsonValue& value : result.toArray()) {
                const QJsonObject object = value.toObject();
                const QJsonObject location = object.value(QStringLiteral("location")).toObject();
                const QJsonObject start =
                    location.value(QStringLiteral("range")).toObject().value(QStringLiteral("start")).toObject();
                symbols.append(WorkspaceSymbol{
                    object.value(QStringLiteral("name")).toString(),
                    symbolKindName(object.value(QStringLiteral("kind")).toInt()),
                    SourceLocation{uriToPath(location.value(QStringLiteral("uri")).toString()),
                                   start.value(QStringLiteral("line")).toInt(),
                                   start.value(QStringLiteral("character")).toInt()},
                });
            }
            emit workspaceSymbolsReady(symbols);
        });
}

void LspClient::requestCodeActions(const QString& path, int line, int character)
{
    const QJsonObject position{
        {QStringLiteral("line"), line},
        {QStringLiteral("character"), character},
    };
    QJsonObject params = positionParams(path, line, character);
    params.insert(QStringLiteral("range"),
                  QJsonObject{{QStringLiteral("start"), position}, {QStringLiteral("end"), position}});
    params.insert(QStringLiteral("context"), QJsonObject{{QStringLiteral("diagnostics"), QJsonArray{}}});

    sendCancellableRequest(QStringLiteral("codeActions:") + path, QStringLiteral("textDocument/codeAction"), params,
                           [this, path](const QJsonValue& result, const QJsonObject& error) {
                               if (!error.isEmpty()) {
                                   emit logMessage(error.value(QStringLiteral("message")).toString());
                                   return;
                               }

                               QVector<CodeAction> actions;
                               for (const QJsonValue& value : result.toArray()) {
                                   const QJsonObject object = value.toObject();
                                   const QString title = object.value(QStringLiteral("title")).toString();
                                   const QJsonObject editObject = object.value(QStringLiteral("edit")).toObject();
                                   if (title.isEmpty() || editObject.isEmpty()) {
                                       continue;
                                   }

                                   CodeAction action;
                                   action.title = title;
                                   action.kind = object.value(QStringLiteral("kind")).toString();
                                   action.edit = parseWorkspaceEdit(editObject);
                                   if (!action.edit.changes.isEmpty()) {
                                       actions.append(action);
                                   }
                               }
                               emit codeActionsReady(path, actions);
                           });
}

void LspClient::requestFormatting(const QString& path)
{
    const QJsonObject params{
        {QStringLiteral("textDocument"), QJsonObject{{QStringLiteral("uri"), pathToUri(path)}}},
        {QStringLiteral("options"),
         QJsonObject{{QStringLiteral("tabSize"), 4}, {QStringLiteral("insertSpaces"), true}}},
    };

    sendCancellableRequest(QStringLiteral("formatting:") + path, QStringLiteral("textDocument/formatting"), params,
                           [this, path](const QJsonValue& result, const QJsonObject& error) {
                               if (!error.isEmpty()) {
                                   emit logMessage(error.value(QStringLiteral("message")).toString());
                                   return;
                               }
                               WorkspaceEdit edit;
                               const QVector<TextEdit> edits = parseTextEdits(result.toArray());
                               if (!edits.isEmpty()) {
                                   edit.changes.insert(path, edits);
                               }
                               emit formattingReady(path, edit);
                           });
}

void LspClient::requestReferences(const QString& path, int line, int character)
{
    QJsonObject params = positionParams(path, line, character);
    params.insert(QStringLiteral("context"), QJsonObject{{QStringLiteral("includeDeclaration"), true}});

    sendCancellableRequest(QStringLiteral("references:") + path, QStringLiteral("textDocument/references"), params,
                           [this, path](const QJsonValue& result, const QJsonObject& error) {
                               if (!error.isEmpty()) {
                                   emit logMessage(error.value(QStringLiteral("message")).toString());
                                   return;
                               }
                               emit referencesReady(path, parseLocations(result));
                           });
}

void LspClient::requestRename(const QString& path, int line, int character, const QString& newName)
{
    QJsonObject params = positionParams(path, line, character);
    params.insert(QStringLiteral("newName"), newName);

    sendCancellableRequest(QStringLiteral("rename:") + path, QStringLiteral("textDocument/rename"), params,
                           [this, path](const QJsonValue& result, const QJsonObject& error) {
                               if (!error.isEmpty()) {
                                   emit logMessage(error.value(QStringLiteral("message")).toString());
                                   return;
                               }
                               emit renameReady(path, parseWorkspaceEdit(result.toObject()));
                           });
}

void LspClient::shutdown()
{
    if (!m_transport->isRunning()) {
        return;
    }
    if (!m_ready) {
        m_transport->stop();
        return;
    }

    m_ready = false;
    sendRequest(QStringLiteral("shutdown"), {}, [this](const QJsonValue&, const QJsonObject&) {
        sendNotification(QStringLiteral("exit"), {});
        QTimer::singleShot(100, m_transport, &JsonRpcTransport::stop);
    });
}

int LspClient::sendRequest(const QString& method, const QJsonObject& params, ResponseHandler handler)
{
    const int id = m_nextId++;
    m_pending.insert(id, std::move(handler));

    QJsonObject message{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("method"), method},
    };
    if (!params.isEmpty()) {
        message.insert(QStringLiteral("params"), params);
    }
    m_transport->send(message);
    return id;
}

int LspClient::sendCancellableRequest(const QString& key, const QString& method, const QJsonObject& params,
                                      ResponseHandler handler)
{
    const auto previous = m_lastRequestByKey.find(key);
    if (previous != m_lastRequestByKey.end() && m_pending.contains(previous.value())) {
        const int previousId = previous.value();
        m_transport->send(QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("method"), QStringLiteral("$/cancelRequest")},
            {QStringLiteral("params"), QJsonObject{{QStringLiteral("id"), previousId}}},
        });
        m_pending.remove(previousId);
    }

    const int id = sendRequest(method, params, std::move(handler));
    m_lastRequestByKey.insert(key, id);
    return id;
}

void LspClient::sendNotification(const QString& method, const QJsonObject& params)
{
    m_transport->send(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), params},
    });
}

void LspClient::onMessage(const QJsonObject& message)
{
    if (message.contains(QStringLiteral("method"))) {
        if (message.contains(QStringLiteral("id"))) {
            handleServerRequest(message);
        } else {
            handleNotification(message.value(QStringLiteral("method")).toString(),
                               message.value(QStringLiteral("params")).toObject());
        }
        return;
    }

    if (!message.contains(QStringLiteral("id"))) {
        return;
    }

    const int id = message.value(QStringLiteral("id")).toInt(-1);
    auto it = m_pending.find(id);
    if (it == m_pending.end()) {
        return;
    }

    ResponseHandler handler = std::move(it.value());
    m_pending.erase(it);
    for (auto keyIt = m_lastRequestByKey.begin(); keyIt != m_lastRequestByKey.end();) {
        if (keyIt.value() == id) {
            keyIt = m_lastRequestByKey.erase(keyIt);
        } else {
            ++keyIt;
        }
    }
    handler(message.value(QStringLiteral("result")), message.value(QStringLiteral("error")).toObject());
}

void LspClient::onTransportStarted()
{
    emit stateChanged(QStringLiteral("initializing"));

    const QJsonObject params{
        {QStringLiteral("processId"), QJsonValue(double(QCoreApplication::applicationPid()))},
        {QStringLiteral("clientInfo"),
         QJsonObject{{QStringLiteral("name"), QStringLiteral("Loom")},
                     {QStringLiteral("version"), QCoreApplication::applicationVersion()}}},
        {QStringLiteral("rootUri"), pathToUri(m_config.rootPath)},
        {QStringLiteral("capabilities"), clientCapabilities()},
        {QStringLiteral("workspaceFolders"),
         QJsonArray{QJsonObject{{QStringLiteral("uri"), pathToUri(m_config.rootPath)},
                                {QStringLiteral("name"), QFileInfo(m_config.rootPath).fileName()}}}},
    };

    sendRequest(QStringLiteral("initialize"), params, [this](const QJsonValue& result, const QJsonObject& error) {
        Q_UNUSED(result);
        if (!error.isEmpty()) {
            emit initialized(false, error.value(QStringLiteral("message")).toString());
            emit stateChanged(QStringLiteral("error"));
            return;
        }

        m_ready = true;
        sendNotification(QStringLiteral("initialized"), {});
        flushPendingOpens();
        emit initialized(true, {});
        emit stateChanged(QStringLiteral("ready"));
    });
}

void LspClient::handleServerRequest(const QJsonObject& message)
{
    const QJsonValue id = message.value(QStringLiteral("id"));
    const QString method = message.value(QStringLiteral("method")).toString();
    const QJsonObject params = message.value(QStringLiteral("params")).toObject();

    if (method == QStringLiteral("workspace/configuration")) {
        QJsonArray result;
        const QJsonArray items = params.value(QStringLiteral("items")).toArray();
        for (const QJsonValue& value : items) {
            const QString section = value.toObject().value(QStringLiteral("section")).toString();
            if (section == QStringLiteral("python") && !m_config.pythonInterpreter.isEmpty()) {
                result.append(QJsonObject{{QStringLiteral("pythonPath"), m_config.pythonInterpreter}});
            } else if (section.isEmpty() && m_config.languageId == QStringLiteral("javascript")) {
                result.append(QJsonObject{
                    {QStringLiteral("typescript"),
                     QJsonObject{{QStringLiteral("tsserver"),
                                  QJsonObject{{QStringLiteral("maxTsServerMemory"), kTypeScriptServerMemoryMb}}}}},
                });
            } else {
                result.append(QJsonObject{});
            }
        }
        replyToServer(id, result);
        return;
    }

    if (method == QStringLiteral("workspace/applyEdit")) {
        replyToServer(id, QJsonObject{{QStringLiteral("applied"), false},
                                      {QStringLiteral("failureReason"), QStringLiteral("Not supported yet")}});
        return;
    }

    replyToServer(id, QJsonValue::Null);
}

void LspClient::handleNotification(const QString& method, const QJsonObject& params)
{
    if (method == QStringLiteral("textDocument/publishDiagnostics")) {
        const QString path = uriToPath(params.value(QStringLiteral("uri")).toString());
        QVector<Diagnostic> diagnostics;
        for (const QJsonValue& value : params.value(QStringLiteral("diagnostics")).toArray()) {
            const QJsonObject item = value.toObject();
            const QJsonObject range = item.value(QStringLiteral("range")).toObject();
            const QJsonObject start = range.value(QStringLiteral("start")).toObject();
            const QJsonObject end = range.value(QStringLiteral("end")).toObject();

            Diagnostic diagnostic;
            diagnostic.startLine = start.value(QStringLiteral("line")).toInt();
            diagnostic.startColumn = start.value(QStringLiteral("character")).toInt();
            diagnostic.endLine = end.value(QStringLiteral("line")).toInt();
            diagnostic.endColumn = end.value(QStringLiteral("character")).toInt();
            diagnostic.severity = DiagnosticSeverity(item.value(QStringLiteral("severity")).toInt(1));
            diagnostic.message = item.value(QStringLiteral("message")).toString();
            diagnostic.source = item.value(QStringLiteral("source")).toString();
            diagnostic.code = codeText(item.value(QStringLiteral("code")));
            diagnostics.append(diagnostic);
        }
        emit diagnosticsReady(path, diagnostics);
        return;
    }

    if (method == QStringLiteral("window/logMessage") || method == QStringLiteral("window/showMessage")) {
        const QString text = params.value(QStringLiteral("message")).toString();
        if (!text.isEmpty()) {
            emit logMessage(text);
        }
    }
}

void LspClient::flushPendingOpens()
{
    for (auto it = m_pendingOpens.begin(); it != m_pendingOpens.end(); ++it) {
        const QString path = it.key();
        const PendingOpen& pending = it.value();
        m_opened.insert(path);
        m_versions[path] = 1;
        m_lastSentText[path] = pending.text;

        sendNotification(
            QStringLiteral("textDocument/didOpen"),
            QJsonObject{
                {QStringLiteral("textDocument"), QJsonObject{{QStringLiteral("uri"), pathToUri(path)},
                                                             {QStringLiteral("languageId"), pending.languageId},
                                                             {QStringLiteral("version"), 1},
                                                             {QStringLiteral("text"), pending.text}}},
            });
    }
    m_pendingOpens.clear();
}

void LspClient::applyCompletionResult(const QString& path, const QJsonValue& result)
{
    QJsonArray items;
    if (result.isArray()) {
        items = result.toArray();
    } else if (result.isObject()) {
        items = result.toObject().value(QStringLiteral("items")).toArray();
    }

    QVector<CompletionItem> completionItems;
    completionItems.reserve(items.size());

    for (const QJsonValue& value : items) {
        const QJsonObject object = value.toObject();
        CompletionItem item;
        item.label = object.value(QStringLiteral("label")).toString();
        if (item.label.isEmpty()) {
            continue;
        }
        item.detail = object.value(QStringLiteral("detail")).toString();
        item.documentation = documentationText(object.value(QStringLiteral("documentation")));
        item.insertText = object.value(QStringLiteral("insertText")).toString(item.label);

        const QJsonObject textEdit = object.value(QStringLiteral("textEdit")).toObject();
        if (!textEdit.isEmpty()) {
            item.insertText = textEdit.value(QStringLiteral("newText")).toString(item.insertText);
            QJsonObject range = textEdit.value(QStringLiteral("range")).toObject();
            if (range.isEmpty()) {
                range = textEdit.value(QStringLiteral("insert")).toObject();
            }
            const QJsonObject start = range.value(QStringLiteral("start")).toObject();
            const QJsonObject end = range.value(QStringLiteral("end")).toObject();
            if (!start.isEmpty() && !end.isEmpty()) {
                item.replaceStartLine = start.value(QStringLiteral("line")).toInt();
                item.replaceStartColumn = start.value(QStringLiteral("character")).toInt();
                item.replaceEndLine = end.value(QStringLiteral("line")).toInt();
                item.replaceEndColumn = end.value(QStringLiteral("character")).toInt();
            }
        }

        completionItems.append(item);
    }

    emit completionReady(path, completionItems);
}

void LspClient::applyDefinitionResult(const QJsonValue& result)
{
    QJsonObject location;
    if (result.isArray() && !result.toArray().isEmpty()) {
        location = result.toArray().first().toObject();
    } else if (result.isObject()) {
        location = result.toObject();
    }

    if (location.isEmpty()) {
        emit logMessage(tr("No definition found"));
        return;
    }

    QString uri = location.value(QStringLiteral("uri")).toString();
    if (uri.isEmpty()) {
        uri = location.value(QStringLiteral("targetUri")).toString();
    }

    QJsonObject range = location.value(QStringLiteral("range")).toObject();
    if (range.isEmpty()) {
        range = location.value(QStringLiteral("targetSelectionRange")).toObject();
    }
    const QJsonObject start = range.value(QStringLiteral("start")).toObject();

    emit definitionReady(uriToPath(uri), start.value(QStringLiteral("line")).toInt(),
                         start.value(QStringLiteral("character")).toInt());
}

QString LspClient::hoverText(const QJsonValue& contents) const
{
    if (contents.isString()) {
        return contents.toString();
    }
    if (contents.isArray()) {
        QStringList parts;
        for (const QJsonValue& value : contents.toArray()) {
            const QString part = hoverText(value);
            if (!part.isEmpty()) {
                parts.append(part);
            }
        }
        return parts.join(QStringLiteral("\n\n"));
    }
    if (contents.isObject()) {
        const QJsonObject object = contents.toObject();
        const QString value = object.value(QStringLiteral("value")).toString();
        const QString language = object.value(QStringLiteral("language")).toString();
        if (!language.isEmpty() && !value.isEmpty()) {
            return QStringLiteral("```%1\n%2\n```").arg(language, value);
        }
        return value;
    }
    return {};
}

QString LspClient::symbolKindName(int kind) const
{
    static const char* names[] = {
        "File",       "Module",      "Namespace", "Package",   "Class",         "Method",   "Property",
        "Field",      "Constructor", "Enum",      "Interface", "Function",      "Variable", "Constant",
        "String",     "Number",      "Boolean",   "Array",     "Object",        "Key",      "Null",
        "EnumMember", "Struct",      "Event",     "Operator",  "TypeParameter",
    };
    if (kind < 1 || kind > int(sizeof(names) / sizeof(names[0]))) {
        return QStringLiteral("Unknown");
    }
    return QString::fromLatin1(names[kind - 1]);
}

QVector<DocumentSymbol> LspClient::parseDocumentSymbols(const QJsonArray& array) const
{
    QVector<DocumentSymbol> symbols;

    for (const QJsonValue& value : array) {
        const QJsonObject object = value.toObject();
        DocumentSymbol symbol;
        symbol.name = object.value(QStringLiteral("name")).toString();
        symbol.kind = symbolKindName(object.value(QStringLiteral("kind")).toInt());

        QJsonObject start;
        if (object.contains(QStringLiteral("selectionRange"))) {
            start = object.value(QStringLiteral("selectionRange")).toObject().value(QStringLiteral("start")).toObject();
        } else {
            start = object.value(QStringLiteral("location"))
                        .toObject()
                        .value(QStringLiteral("range"))
                        .toObject()
                        .value(QStringLiteral("start"))
                        .toObject();
        }
        symbol.line = start.value(QStringLiteral("line")).toInt();
        symbol.column = start.value(QStringLiteral("character")).toInt();
        symbol.children = parseDocumentSymbols(object.value(QStringLiteral("children")).toArray());
        symbols.append(symbol);
    }

    return symbols;
}

WorkspaceEdit LspClient::parseWorkspaceEdit(const QJsonObject& edit) const
{
    WorkspaceEdit result;

    const QJsonObject changes = edit.value(QStringLiteral("changes")).toObject();
    for (auto it = changes.begin(); it != changes.end(); ++it) {
        const QVector<TextEdit> edits = parseTextEdits(it.value().toArray());
        if (!edits.isEmpty()) {
            result.changes.insert(uriToPath(it.key()), edits);
        }
    }

    for (const QJsonValue& value : edit.value(QStringLiteral("documentChanges")).toArray()) {
        const QJsonObject change = value.toObject();
        if (!change.contains(QStringLiteral("textDocument"))) {
            continue;
        }
        const QString path =
            uriToPath(change.value(QStringLiteral("textDocument")).toObject().value(QStringLiteral("uri")).toString());
        const QVector<TextEdit> edits = parseTextEdits(change.value(QStringLiteral("edits")).toArray());
        if (!path.isEmpty() && !edits.isEmpty()) {
            result.changes[path].append(edits);
        }
    }

    return result;
}

QVector<TextEdit> LspClient::parseTextEdits(const QJsonArray& edits) const
{
    QVector<TextEdit> result;
    result.reserve(edits.size());

    for (const QJsonValue& value : edits) {
        const QJsonObject object = value.toObject();
        const QJsonObject range = object.value(QStringLiteral("range")).toObject();
        const QJsonObject start = range.value(QStringLiteral("start")).toObject();
        const QJsonObject end = range.value(QStringLiteral("end")).toObject();
        if (start.isEmpty() || end.isEmpty()) {
            continue;
        }

        TextEdit edit;
        edit.startLine = start.value(QStringLiteral("line")).toInt();
        edit.startColumn = start.value(QStringLiteral("character")).toInt();
        edit.endLine = end.value(QStringLiteral("line")).toInt();
        edit.endColumn = end.value(QStringLiteral("character")).toInt();
        edit.newText = object.value(QStringLiteral("newText")).toString();
        result.append(edit);
    }

    return result;
}

QVector<SourceLocation> LspClient::parseLocations(const QJsonValue& result) const
{
    QVector<SourceLocation> locations;

    const auto add = [&locations](const QJsonObject& object) {
        QString uri = object.value(QStringLiteral("uri")).toString();
        if (uri.isEmpty()) {
            uri = object.value(QStringLiteral("targetUri")).toString();
        }
        if (uri.isEmpty()) {
            return;
        }

        QJsonObject range = object.value(QStringLiteral("range")).toObject();
        if (range.isEmpty()) {
            range = object.value(QStringLiteral("targetSelectionRange")).toObject();
        }
        const QJsonObject start = range.value(QStringLiteral("start")).toObject();
        locations.append(SourceLocation{uriToPath(uri), start.value(QStringLiteral("line")).toInt(),
                                        start.value(QStringLiteral("character")).toInt()});
    };

    if (result.isArray()) {
        for (const QJsonValue& value : result.toArray()) {
            add(value.toObject());
        }
    } else if (result.isObject()) {
        add(result.toObject());
    }

    return locations;
}

QJsonObject LspClient::clientCapabilities() const
{
    return QJsonObject{
        {QStringLiteral("textDocument"),
         QJsonObject{
             {QStringLiteral("synchronization"),
              QJsonObject{{QStringLiteral("dynamicRegistration"), false}, {QStringLiteral("didSave"), true}}},
             {QStringLiteral("completion"),
              QJsonObject{
                  {QStringLiteral("dynamicRegistration"), false},
                  {QStringLiteral("contextSupport"), true},
                  {QStringLiteral("completionItem"),
                   QJsonObject{
                       {QStringLiteral("snippetSupport"), true},
                       {QStringLiteral("documentationFormat"),
                        QJsonArray{QStringLiteral("markdown"), QStringLiteral("plaintext")}},
                       {QStringLiteral("resolveSupport"),
                        QJsonObject{{QStringLiteral("properties"),
                                     QJsonArray{QStringLiteral("documentation"), QStringLiteral("detail")}}}},
                   }},
              }},
             {QStringLiteral("hover"),
              QJsonObject{{QStringLiteral("contentFormat"),
                           QJsonArray{QStringLiteral("markdown"), QStringLiteral("plaintext")}}}},
             {QStringLiteral("definition"), QJsonObject{{QStringLiteral("linkSupport"), true}}},
             {QStringLiteral("references"), QJsonObject{}},
             {QStringLiteral("rename"), QJsonObject{{QStringLiteral("prepareSupport"), true}}},
             {QStringLiteral("formatting"), QJsonObject{}},
             {QStringLiteral("documentSymbol"),
              QJsonObject{{QStringLiteral("hierarchicalDocumentSymbolSupport"), true}}},
             {QStringLiteral("publishDiagnostics"),
              QJsonObject{{QStringLiteral("relatedInformation"), true}, {QStringLiteral("versionSupport"), true}}},
         }},
        {QStringLiteral("workspace"), QJsonObject{{QStringLiteral("workspaceFolders"), true},
                                                  {QStringLiteral("configuration"), true},
                                                  {QStringLiteral("applyEdit"), true}}},
        {QStringLiteral("window"), QJsonObject{{QStringLiteral("workDoneProgress"), true}}},
    };
}

QJsonObject LspClient::positionParams(const QString& path, int line, int character) const
{
    return QJsonObject{
        {QStringLiteral("textDocument"), QJsonObject{{QStringLiteral("uri"), pathToUri(path)}}},
        {QStringLiteral("position"),
         QJsonObject{{QStringLiteral("line"), line}, {QStringLiteral("character"), character}}},
    };
}

void LspClient::replyToServer(const QJsonValue& id, const QJsonValue& result)
{
    m_transport->send(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("result"), result},
    });
}

} // namespace loom
