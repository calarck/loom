// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "dap/DapClient.h"

#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace loom;

class TestNodeDebug : public QObject
{
    Q_OBJECT

private slots:
    void breakpointAndVariables();
};

void TestNodeDebug::breakpointAndVariables()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QFile file(dir.filePath(QStringLiteral("sample.js")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("function add(a, b) {\n  const sum = a + b;\n  return sum;\n}\nconsole.log(add(1, 2));\n");
    file.close();

    // Resolve symlinks: on macOS /var/folders is a link to /private/var, and
    // the debugger reports the real path.
    const QString sourcePath = QFileInfo(file.fileName()).canonicalFilePath();
    const QString workingDirectory = QFileInfo(dir.path()).canonicalFilePath();

    DapClient client;
    QString error;
    QVERIFY2(client.start(QStringLiteral("node"), {QStringLiteral(TEST_RESOURCE_DIR "/node-dap-adapter.js")},
                          workingDirectory, &error),
             qPrintable(error));

    QSignalSpy initialized(&client, &DapClient::initialized);
    QTRY_VERIFY_WITH_TIMEOUT(initialized.count() > 0, 15000);

    client.setBreakpoints(sourcePath, {3});
    client.launch(sourcePath, {}, workingDirectory);

    QSignalSpy stopped(&client, &DapClient::stopped);
    QTRY_VERIFY_WITH_TIMEOUT(stopped.count() > 0, 20000);
    const int threadId = stopped.at(0).at(0).toInt();
    QVERIFY(threadId > 0);

    QVector<StackFrame> frames;
    connect(&client, &DapClient::stackReady, this, [&frames](const QVector<StackFrame>& value) { frames = value; });
    client.requestState(threadId);
    QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty(), 10000);
    QCOMPARE(frames.first().name, QStringLiteral("add"));
    QCOMPARE(frames.first().line, 3);

    QVector<Variable> scopes;
    connect(&client, &DapClient::scopesReady, this, [&scopes](int, const QVector<Variable>& value) { scopes = value; });
    client.requestScopes(frames.first().id);
    QTRY_VERIFY_WITH_TIMEOUT(!scopes.isEmpty(), 10000);

    QVector<Variable> variables;
    connect(&client, &DapClient::variablesReady, this,
            [&variables](int, const QVector<Variable>& value) { variables = value; });
    client.requestVariables(scopes.first().variablesReference);
    QTRY_VERIFY_WITH_TIMEOUT(!variables.isEmpty(), 10000);

    bool foundSum = false;
    for (const Variable& variable : variables) {
        if (variable.name == QStringLiteral("sum") && variable.value == QStringLiteral("3")) {
            foundSum = true;
        }
    }
    QVERIFY(foundSum);

    QSignalSpy terminated(&client, &DapClient::terminated);
    client.continueExecution(threadId);
    QTRY_VERIFY_WITH_TIMEOUT(terminated.count() > 0, 20000);

    client.disconnect();
}

QTEST_GUILESS_MAIN(TestNodeDebug)

#include "test_node_debug.moc"
