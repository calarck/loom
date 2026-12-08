// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "mcp/McpServer.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace loom;

namespace {

QJsonObject request(McpServer& server, int id, const QString& method, const QJsonObject& params = {})
{
    const QJsonObject message{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), params},
    };
    bool hasResponse = false;
    return server.handleMessage(message, &hasResponse);
}

QString toolText(const QJsonObject& response)
{
    return response.value(QStringLiteral("result"))
        .toObject()
        .value(QStringLiteral("content"))
        .toArray()
        .first()
        .toObject()
        .value(QStringLiteral("text"))
        .toString();
}

} // namespace

class TestMcpServer : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void initialize();
    void toolsList();
    void readAndSearch();
    void pathEscape();
    void createFile();
    void customTool();

private:
    QTemporaryDir m_dir;
};

void TestMcpServer::init()
{
    QVERIFY(m_dir.isValid());
    QFile file(m_dir.filePath(QStringLiteral("hello.txt")));
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write("hello\nworld\n");
}

void TestMcpServer::initialize()
{
    McpServer server;
    server.setWorkspaceRoot(m_dir.path());

    const QJsonObject response = request(server, 1, QStringLiteral("initialize"),
                                         {{QStringLiteral("protocolVersion"), QStringLiteral("2025-03-26")}});
    QCOMPARE(response.value(QStringLiteral("result"))
                 .toObject()
                 .value(QStringLiteral("serverInfo"))
                 .toObject()
                 .value(QStringLiteral("name"))
                 .toString(),
             QStringLiteral("loom"));
}

void TestMcpServer::toolsList()
{
    McpServer server;
    server.setWorkspaceRoot(m_dir.path());

    const QJsonObject response = request(server, 2, QStringLiteral("tools/list"));
    const QJsonArray tools =
        response.value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray();
    QVERIFY(!tools.isEmpty());

    bool hasReadFile = false;
    for (const QJsonValue& value : tools) {
        if (value.toObject().value(QStringLiteral("name")).toString() == QStringLiteral("read_file")) {
            hasReadFile = true;
        }
    }
    QVERIFY(hasReadFile);
}

void TestMcpServer::readAndSearch()
{
    McpServer server;
    server.setWorkspaceRoot(m_dir.path());

    const QJsonObject read = request(
        server, 3, QStringLiteral("tools/call"),
        QJsonObject{{QStringLiteral("name"), QStringLiteral("read_file")},
                    {QStringLiteral("arguments"), QJsonObject{{QStringLiteral("path"), QStringLiteral("hello.txt")}}}});
    QCOMPARE(toolText(read), QStringLiteral("hello\nworld\n"));

    const QJsonObject search = request(
        server, 4, QStringLiteral("tools/call"),
        QJsonObject{{QStringLiteral("name"), QStringLiteral("search_text")},
                    {QStringLiteral("arguments"), QJsonObject{{QStringLiteral("query"), QStringLiteral("world")}}}});
    QVERIFY(toolText(search).contains(QStringLiteral("hello.txt")));
}

void TestMcpServer::pathEscape()
{
    const QString outside = QDir(m_dir.path()).filePath(QStringLiteral("../loom-outside-test.txt"));
    QFile file(outside);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("outside");
    file.close();

    McpServer server;
    server.setWorkspaceRoot(m_dir.path());

    const QJsonObject response =
        request(server, 5, QStringLiteral("tools/call"),
                QJsonObject{{QStringLiteral("name"), QStringLiteral("read_file")},
                            {QStringLiteral("arguments"),
                             QJsonObject{{QStringLiteral("path"), QStringLiteral("../loom-outside-test.txt")}}}});

    QVERIFY(response.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool());
    QFile::remove(outside);
}

void TestMcpServer::createFile()
{
    McpServer server;
    server.setWorkspaceRoot(m_dir.path());

    const QJsonObject arguments{{QStringLiteral("path"), QStringLiteral("sub/new.txt")},
                                {QStringLiteral("content"), QStringLiteral("content")}};
    const QJsonObject first = request(server, 6, QStringLiteral("tools/call"),
                                      QJsonObject{{QStringLiteral("name"), QStringLiteral("create_new_file")},
                                                  {QStringLiteral("arguments"), arguments}});
    QVERIFY(!first.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool());
    QVERIFY(QFile::exists(m_dir.filePath(QStringLiteral("sub/new.txt"))));

    const QJsonObject second = request(server, 7, QStringLiteral("tools/call"),
                                       QJsonObject{{QStringLiteral("name"), QStringLiteral("create_new_file")},
                                                   {QStringLiteral("arguments"), arguments}});
    QVERIFY(second.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool());
}

void TestMcpServer::customTool()
{
    McpServer server;
    server.setWorkspaceRoot(m_dir.path());
    server.registerTool(QStringLiteral("ide_echo"), QStringLiteral("Echo text"),
                        QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}},
                        [](const QJsonObject& arguments, bool* isError) {
                            *isError = false;
                            return arguments.value(QStringLiteral("text")).toString();
                        });

    const QJsonObject list = request(server, 8, QStringLiteral("tools/list"));
    bool found = false;
    for (const QJsonValue& value :
         list.value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray()) {
        if (value.toObject().value(QStringLiteral("name")).toString() == QStringLiteral("ide_echo")) {
            found = true;
        }
    }
    QVERIFY(found);

    const QJsonObject call = request(
        server, 9, QStringLiteral("tools/call"),
        QJsonObject{{QStringLiteral("name"), QStringLiteral("ide_echo")},
                    {QStringLiteral("arguments"), QJsonObject{{QStringLiteral("text"), QStringLiteral("hi")}}}});
    QCOMPARE(toolText(call), QStringLiteral("hi"));
}

QTEST_GUILESS_MAIN(TestMcpServer)

#include "test_mcp_server.moc"
