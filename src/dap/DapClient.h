// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QStringList>
#include <QVector>

#include <functional>

namespace loom {

class JsonRpcTransport;

struct StackFrame
{
    int id = 0;
    QString name;
    QString path;
    int line = 1;
    int column = 1;
};

struct Variable
{
    QString name;
    QString value;
    QString type;
    int variablesReference = 0;
};

class DapClient : public QObject
{
    Q_OBJECT

public:
    explicit DapClient(QObject* parent = nullptr);
    ~DapClient() override;

    bool start(const QString& adapterProgram, const QStringList& adapterArguments, const QString& workingDirectory,
               QString* errorMessage);
    void launch(const QString& program, const QStringList& arguments, const QString& workingDirectory,
                const QString& interpreter = {});
    void setExtraSearchPaths(const QStringList& paths);
    void setBreakpoints(const QString& path, const QVector<int>& lines);

    void continueExecution(int threadId);
    void next(int threadId);
    void stepIn(int threadId);
    void stepOut(int threadId);
    void pause(int threadId);
    void requestState(int threadId);
    void requestScopes(int frameId);
    void requestVariables(int variablesReference);
    void disconnect();

    bool isRunning() const;

signals:
    void initialized();
    void stopped(int threadId, const QString& reason);
    void continued(int threadId);
    void terminated();
    void outputReady(const QString& text);
    void stackReady(const QVector<StackFrame>& frames);
    void scopesReady(int frameId, const QVector<Variable>& scopes);
    void variablesReady(int variablesReference, const QVector<Variable>& variables);
    void stateChanged(const QString& state);
    void logMessage(const QString& message);

private:
    using ResponseHandler = std::function<void(const QJsonValue&, const QJsonObject&)>;

    void onStarted();
    void onMessage(const QJsonObject& message);
    void handleEvent(const QString& event, const QJsonObject& body);
    void handleReverseRequest(const QJsonObject& message);
    void sendRequest(const QString& command, const QJsonObject& arguments, ResponseHandler handler);
    void replyToRequest(const QJsonValue& requestSeq, const QJsonValue& result);
    void replyError(const QJsonValue& requestSeq, const QString& message);

    JsonRpcTransport* m_transport = nullptr;
    QHash<int, ResponseHandler> m_pending;
    int m_nextSeq = 1;
    int m_threadId = 0;
    bool m_running = false;
};

} // namespace loom
