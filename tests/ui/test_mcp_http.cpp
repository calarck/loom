// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "mcp/McpHttpServer.h"
#include "mcp/McpServer.h"
#include "mcp/McpService.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include <QElapsedTimer>

using namespace loom;

class TestMcpHttp : public QObject
{
    Q_OBJECT

private slots:
    void httpRoundTrip();
    void sseNotifications();
    void serviceStartStop();
};

namespace {

QByteArray httpPost(quint16 port, const QByteArray& body, const QByteArray& token)
{
    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, port);
    if (!socket.waitForConnected(2000)) {
        return {};
    }

    QByteArray request =
        "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nConnection: close\r\n";
    if (!token.isEmpty()) {
        request += "Authorization: Bearer " + token + "\r\n";
    }
    request += "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;

    socket.write(request);
    socket.waitForBytesWritten(2000);

    QByteArray response;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 3000) {
        QCoreApplication::processEvents();
        if (socket.waitForReadyRead(50)) {
            response += socket.readAll();
        }
        if (socket.state() == QAbstractSocket::UnconnectedState) {
            response += socket.readAll();
            break;
        }
    }

    return response;
}

QJsonObject responseBody(const QByteArray& response)
{
    const int separator = response.indexOf("\r\n\r\n");
    if (separator < 0) {
        return {};
    }
    return QJsonDocument::fromJson(response.mid(separator + 4)).object();
}

} // namespace

void TestMcpHttp::httpRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    McpServer mcp;
    mcp.setWorkspaceRoot(dir.path());
    mcp.registerTool(QStringLiteral("ide_ping"), QStringLiteral("Ping"),
                     QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}},
                     [](const QJsonObject&, bool* isError) {
                         *isError = false;
                         return QStringLiteral("pong");
                     });

    McpHttpServer server(&mcp);
    server.setToken(QByteArrayLiteral("test-token"));

    QString error;
    QVERIFY2(server.listen(QHostAddress::LocalHost, 0, &error), qPrintable(error));

    const QJsonObject initialize{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 1},
        {QStringLiteral("method"), QStringLiteral("initialize")},
        {QStringLiteral("params"), QJsonObject{}},
    };

    const QByteArray unauthorized =
        httpPost(server.port(), QJsonDocument(initialize).toJson(QJsonDocument::Compact), {});
    QVERIFY(unauthorized.startsWith("HTTP/1.1 401"));

    const QByteArray authorized = httpPost(server.port(), QJsonDocument(initialize).toJson(QJsonDocument::Compact),
                                           QByteArrayLiteral("test-token"));
    QVERIFY(authorized.startsWith("HTTP/1.1 200"));
    QCOMPARE(responseBody(authorized)
                 .value(QStringLiteral("result"))
                 .toObject()
                 .value(QStringLiteral("serverInfo"))
                 .toObject()
                 .value(QStringLiteral("name"))
                 .toString(),
             QStringLiteral("loom"));

    const QJsonObject list{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 2},
        {QStringLiteral("method"), QStringLiteral("tools/list")},
    };
    const QByteArray listResponse =
        httpPost(server.port(), QJsonDocument(list).toJson(QJsonDocument::Compact), QByteArrayLiteral("test-token"));
    bool found = false;
    for (const QJsonValue& value : responseBody(listResponse)
                                       .value(QStringLiteral("result"))
                                       .toObject()
                                       .value(QStringLiteral("tools"))
                                       .toArray()) {
        if (value.toObject().value(QStringLiteral("name")).toString() == QStringLiteral("ide_ping")) {
            found = true;
        }
    }
    QVERIFY(found);

    server.close();
}

void TestMcpHttp::sseNotifications()
{
    McpServer mcp;
    McpHttpServer server(&mcp);
    server.setToken(QStringLiteral("test-token"));

    QString error;
    QVERIFY2(server.listen(QHostAddress::LocalHost, 0, &error), qPrintable(error));

    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, server.port());
    QVERIFY(socket.waitForConnected(2000));

    const QByteArray request =
        "GET /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nAccept: text/event-stream\r\nAuthorization: Bearer "
        "test-token\r\n\r\n";
    socket.write(request);
    socket.waitForBytesWritten(2000);

    QByteArray response;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 2000 && !response.contains("\r\n\r\n")) {
        QCoreApplication::processEvents();
        if (socket.waitForReadyRead(50)) {
            response += socket.readAll();
        }
    }
    QVERIFY(response.startsWith("HTTP/1.1 200"));

    server.broadcastNotification(
        QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                    {QStringLiteral("method"), QStringLiteral("notifications/message")},
                    {QStringLiteral("params"), QJsonObject{{QStringLiteral("data"), QStringLiteral("hello")}}}});

    QByteArray events = response.mid(response.indexOf("\r\n\r\n") + 4);
    timer.restart();
    while (timer.elapsed() < 2000 && !events.contains("hello")) {
        QCoreApplication::processEvents();
        if (socket.waitForReadyRead(50)) {
            events += socket.readAll();
        }
    }
    QVERIFY(events.contains("notifications/message"));
    QVERIFY(events.contains("hello"));

    socket.close();
    server.close();
}

void TestMcpHttp::serviceStartStop()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QStandardPaths::setTestModeEnabled(true);
    const auto restoreTestMode = qScopeGuard([] { QStandardPaths::setTestModeEnabled(false); });

    McpService service;
    QVERIFY(!service.isRunning());

    QString error;
    QVERIFY2(service.start(dir.path(), 0, &error), qPrintable(error));
    QVERIFY(service.isRunning());
    QVERIFY(service.port() > 0);

    const quint16 firstPort = service.port();
    QVERIFY(service.start(dir.path(), 0, &error));
    QCOMPARE(service.port(), firstPort);

    service.stop();
    QVERIFY(!service.isRunning());
    QCOMPARE(service.port(), quint16(0));

    QVERIFY2(service.start(dir.path(), 0, &error), qPrintable(error));
    QVERIFY(service.isRunning());
    service.stop();
}

QTEST_GUILESS_MAIN(TestMcpHttp)

#include "test_mcp_http.moc"
