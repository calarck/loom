// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "dap/DapClient.h"

#include "lsp/JsonRpcTransport.h"

#include <QJsonArray>
#include <QTimer>

namespace loom {

DapClient::DapClient(QObject* parent) : QObject(parent), m_transport(new JsonRpcTransport(this))
{
    connect(m_transport, &JsonRpcTransport::started, this, &DapClient::onStarted);
    connect(m_transport, &JsonRpcTransport::messageReceived, this, &DapClient::onMessage);
    connect(m_transport, &JsonRpcTransport::errorOccurred, this, &DapClient::logMessage);
    connect(m_transport, &JsonRpcTransport::finished, this, [this] {
        m_running = false;
        emit stateChanged(QStringLiteral("stopped"));
    });
}

DapClient::~DapClient() = default;

bool DapClient::start(const QString& adapterProgram, const QStringList& adapterArguments,
                      const QString& workingDirectory, QString* errorMessage)
{
    emit stateChanged(QStringLiteral("starting"));
    return m_transport->start(adapterProgram, adapterArguments, workingDirectory, errorMessage);
}

void DapClient::setExtraSearchPaths(const QStringList& paths) { m_transport->setExtraSearchPaths(paths); }

void DapClient::launch(const QString& program, const QStringList& arguments, const QString& workingDirectory,
                       const QString& interpreter)
{
    QJsonObject launchArguments{
        {QStringLiteral("program"), program},      {QStringLiteral("args"), QJsonArray::fromStringList(arguments)},
        {QStringLiteral("cwd"), workingDirectory}, {QStringLiteral("console"), QStringLiteral("internalConsole")},
        {QStringLiteral("stopOnEntry"), false},    {QStringLiteral("justMyCode"), false},
    };
    if (!interpreter.isEmpty()) {
        launchArguments.insert(QStringLiteral("python"), QJsonArray{interpreter});
    }

    sendRequest(QStringLiteral("launch"), launchArguments, [this](const QJsonValue& result, const QJsonObject& error) {
        Q_UNUSED(result);
        if (!error.isEmpty()) {
            emit logMessage(error.value(QStringLiteral("message")).toString());
            emit stateChanged(QStringLiteral("error"));
            return;
        }
        sendRequest(QStringLiteral("configurationDone"), {}, [](const QJsonValue&, const QJsonObject&) {});
    });
}

void DapClient::setBreakpoints(const QString& path, const QVector<int>& lines)
{
    QJsonArray breakpoints;
    for (int line : lines) {
        breakpoints.append(QJsonObject{{QStringLiteral("line"), line}});
    }

    const QJsonObject arguments{
        {QStringLiteral("source"), QJsonObject{{QStringLiteral("path"), path}}},
        {QStringLiteral("breakpoints"), breakpoints},
    };

    sendRequest(QStringLiteral("setBreakpoints"), arguments,
                [this, path](const QJsonValue& result, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        emit logMessage(error.value(QStringLiteral("message")).toString());
                        return;
                    }
                    const QJsonArray verified = result.toObject().value(QStringLiteral("breakpoints")).toArray();
                    emit logMessage(tr("%1 breakpoint(s) set in %2").arg(verified.size()).arg(path));
                });
}

void DapClient::continueExecution(int threadId)
{
    sendRequest(QStringLiteral("continue"), QJsonObject{{QStringLiteral("threadId"), threadId}},
                [this](const QJsonValue&, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        emit logMessage(error.value(QStringLiteral("message")).toString());
                    }
                });
}

void DapClient::next(int threadId)
{
    sendRequest(QStringLiteral("next"), QJsonObject{{QStringLiteral("threadId"), threadId}},
                [this](const QJsonValue&, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        emit logMessage(error.value(QStringLiteral("message")).toString());
                    }
                });
}

void DapClient::stepIn(int threadId)
{
    sendRequest(QStringLiteral("stepIn"), QJsonObject{{QStringLiteral("threadId"), threadId}},
                [this](const QJsonValue&, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        emit logMessage(error.value(QStringLiteral("message")).toString());
                    }
                });
}

void DapClient::stepOut(int threadId)
{
    sendRequest(QStringLiteral("stepOut"), QJsonObject{{QStringLiteral("threadId"), threadId}},
                [this](const QJsonValue&, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        emit logMessage(error.value(QStringLiteral("message")).toString());
                    }
                });
}

void DapClient::pause(int threadId)
{
    sendRequest(QStringLiteral("pause"), QJsonObject{{QStringLiteral("threadId"), threadId}},
                [](const QJsonValue&, const QJsonObject&) {});
}

void DapClient::requestState(int threadId)
{
    m_threadId = threadId;
    const QJsonObject arguments{
        {QStringLiteral("threadId"), threadId},
        {QStringLiteral("startFrame"), 0},
        {QStringLiteral("levels"), 20},
    };

    sendRequest(QStringLiteral("stackTrace"), arguments, [this](const QJsonValue& result, const QJsonObject& error) {
        if (!error.isEmpty()) {
            emit logMessage(error.value(QStringLiteral("message")).toString());
            return;
        }

        QVector<StackFrame> frames;
        for (const QJsonValue& value : result.toObject().value(QStringLiteral("stackFrames")).toArray()) {
            const QJsonObject object = value.toObject();
            StackFrame frame;
            frame.id = object.value(QStringLiteral("id")).toInt();
            frame.name = object.value(QStringLiteral("name")).toString();
            frame.path = object.value(QStringLiteral("source")).toObject().value(QStringLiteral("path")).toString();
            frame.line = object.value(QStringLiteral("line")).toInt();
            frame.column = object.value(QStringLiteral("column")).toInt();
            frames.append(frame);
        }
        emit stackReady(frames);
    });
}

void DapClient::requestScopes(int frameId)
{
    sendRequest(QStringLiteral("scopes"), QJsonObject{{QStringLiteral("frameId"), frameId}},
                [this, frameId](const QJsonValue& result, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        emit logMessage(error.value(QStringLiteral("message")).toString());
                        return;
                    }

                    QVector<Variable> scopes;
                    for (const QJsonValue& value : result.toObject().value(QStringLiteral("scopes")).toArray()) {
                        const QJsonObject object = value.toObject();
                        scopes.append(Variable{object.value(QStringLiteral("name")).toString(),
                                               {},
                                               QStringLiteral("scope"),
                                               object.value(QStringLiteral("variablesReference")).toInt()});
                    }
                    emit scopesReady(frameId, scopes);
                });
}

void DapClient::requestVariables(int variablesReference)
{
    sendRequest(QStringLiteral("variables"), QJsonObject{{QStringLiteral("variablesReference"), variablesReference}},
                [this, variablesReference](const QJsonValue& result, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        emit logMessage(error.value(QStringLiteral("message")).toString());
                        return;
                    }

                    QVector<Variable> variables;
                    for (const QJsonValue& value : result.toObject().value(QStringLiteral("variables")).toArray()) {
                        const QJsonObject object = value.toObject();
                        variables.append(Variable{object.value(QStringLiteral("name")).toString(),
                                                  object.value(QStringLiteral("value")).toString(),
                                                  object.value(QStringLiteral("type")).toString(),
                                                  object.value(QStringLiteral("variablesReference")).toInt()});
                    }
                    emit variablesReady(variablesReference, variables);
                });
}

void DapClient::disconnect()
{
    if (!m_transport->isRunning()) {
        return;
    }

    sendRequest(QStringLiteral("disconnect"), QJsonObject{{QStringLiteral("terminateDebuggee"), true}},
                [this](const QJsonValue&, const QJsonObject&) {
                    QTimer::singleShot(100, m_transport, &JsonRpcTransport::stop);
                });
    m_running = false;
}

bool DapClient::isRunning() const { return m_running; }

void DapClient::onStarted()
{
    emit stateChanged(QStringLiteral("initializing"));

    const QJsonObject arguments{
        {QStringLiteral("clientID"), QStringLiteral("loom")},
        {QStringLiteral("clientName"), QStringLiteral("Loom IDE")},
        {QStringLiteral("adapterID"), QStringLiteral("debugpy")},
        {QStringLiteral("pathFormat"), QStringLiteral("path")},
        {QStringLiteral("linesStartAt1"), true},
        {QStringLiteral("columnsStartAt1"), true},
        {QStringLiteral("supportsVariableType"), true},
        {QStringLiteral("supportsVariablePaging"), false},
        {QStringLiteral("supportsRunInTerminalRequest"), false},
        {QStringLiteral("locale"), QStringLiteral("en-US")},
    };

    sendRequest(QStringLiteral("initialize"), arguments, [this](const QJsonValue&, const QJsonObject& error) {
        if (!error.isEmpty()) {
            emit logMessage(error.value(QStringLiteral("message")).toString());
            emit stateChanged(QStringLiteral("error"));
            return;
        }
        m_running = true;
        emit stateChanged(QStringLiteral("initialized"));
    });
}

void DapClient::onMessage(const QJsonObject& message)
{
    const QString type = message.value(QStringLiteral("type")).toString();

    if (type == QStringLiteral("response")) {
        const int requestSeq = message.value(QStringLiteral("request_seq")).toInt();
        auto it = m_pending.find(requestSeq);
        if (it == m_pending.end()) {
            return;
        }
        ResponseHandler handler = std::move(it.value());
        m_pending.erase(it);

        QJsonObject error;
        if (!message.value(QStringLiteral("success")).toBool()) {
            error.insert(QStringLiteral("message"), message.value(QStringLiteral("message")).toString());
        }
        handler(message.value(QStringLiteral("body")), error);
        return;
    }

    if (type == QStringLiteral("event")) {
        handleEvent(message.value(QStringLiteral("event")).toString(),
                    message.value(QStringLiteral("body")).toObject());
        return;
    }

    if (type == QStringLiteral("request")) {
        handleReverseRequest(message);
    }
}

void DapClient::handleEvent(const QString& event, const QJsonObject& body)
{
    if (event == QStringLiteral("initialized")) {
        emit initialized();
        return;
    }

    if (event == QStringLiteral("stopped")) {
        m_threadId = body.value(QStringLiteral("threadId")).toInt();
        emit stopped(m_threadId, body.value(QStringLiteral("reason")).toString());
        emit stateChanged(QStringLiteral("stopped"));
        return;
    }

    if (event == QStringLiteral("continued")) {
        emit continued(body.value(QStringLiteral("threadId")).toInt());
        emit stateChanged(QStringLiteral("running"));
        return;
    }

    if (event == QStringLiteral("terminated") || event == QStringLiteral("exited")) {
        m_running = false;
        emit terminated();
        emit stateChanged(QStringLiteral("terminated"));
        return;
    }

    if (event == QStringLiteral("output")) {
        emit outputReady(body.value(QStringLiteral("output")).toString());
    }
}

void DapClient::handleReverseRequest(const QJsonObject& message)
{
    const QJsonValue requestSeq = message.value(QStringLiteral("seq"));
    const QString command = message.value(QStringLiteral("command")).toString();

    if (command == QStringLiteral("runInTerminal") || command == QStringLiteral("startDebugging")) {
        replyError(requestSeq, tr("%1 is not supported").arg(command));
        return;
    }

    replyToRequest(requestSeq, QJsonValue::Null);
}

void DapClient::sendRequest(const QString& command, const QJsonObject& arguments, ResponseHandler handler)
{
    const int seq = m_nextSeq++;
    m_pending.insert(seq, std::move(handler));

    QJsonObject message{
        {QStringLiteral("seq"), seq},
        {QStringLiteral("type"), QStringLiteral("request")},
        {QStringLiteral("command"), command},
    };
    if (!arguments.isEmpty()) {
        message.insert(QStringLiteral("arguments"), arguments);
    }

    m_transport->send(message);
}

void DapClient::replyToRequest(const QJsonValue& requestSeq, const QJsonValue& result)
{
    m_transport->send(QJsonObject{
        {QStringLiteral("seq"), m_nextSeq++},
        {QStringLiteral("type"), QStringLiteral("response")},
        {QStringLiteral("request_seq"), requestSeq},
        {QStringLiteral("success"), true},
        {QStringLiteral("command"), QStringLiteral("")},
        {QStringLiteral("body"), result},
    });
}

void DapClient::replyError(const QJsonValue& requestSeq, const QString& message)
{
    m_transport->send(QJsonObject{
        {QStringLiteral("seq"), m_nextSeq++},
        {QStringLiteral("type"), QStringLiteral("response")},
        {QStringLiteral("request_seq"), requestSeq},
        {QStringLiteral("success"), false},
        {QStringLiteral("message"), message},
        {QStringLiteral("command"), QStringLiteral("")},
    });
}

} // namespace loom
