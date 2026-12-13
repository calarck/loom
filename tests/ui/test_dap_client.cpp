// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "dap/DapClient.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace loom;

class TestDapClient : public QObject
{
    Q_OBJECT

private slots:
    void debugSession();
};

void TestDapClient::debugSession()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString sourcePath = dir.filePath(QStringLiteral("sample.py"));

    DapClient client;
    QString error;
    QVERIFY2(client.start(QStringLiteral(TEST_PYTHON_EXECUTABLE),
                          {QStringLiteral(TEST_FIXTURE_DIR "/mock_dap.py"), sourcePath}, dir.path(), &error),
             qPrintable(error));

    QSignalSpy initialized(&client, &DapClient::initialized);
    QTRY_VERIFY_WITH_TIMEOUT(initialized.count() > 0, 10000);

    client.setBreakpoints(sourcePath, {2});
    client.launch(sourcePath, {}, dir.path());

    QSignalSpy stopped(&client, &DapClient::stopped);
    QTRY_VERIFY_WITH_TIMEOUT(stopped.count() > 0, 10000);
    const int threadId = stopped.at(0).at(0).toInt();
    QVERIFY(threadId > 0);

    QVector<StackFrame> frames;
    connect(&client, &DapClient::stackReady, this, [&frames](const QVector<StackFrame>& value) { frames = value; });
    client.requestState(threadId);
    QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty(), 10000);
    QCOMPARE(frames.first().name, QStringLiteral("main"));
    QCOMPARE(frames.first().line, 2);

    QVector<Variable> scopes;
    connect(&client, &DapClient::scopesReady, this, [&scopes](int, const QVector<Variable>& value) { scopes = value; });
    client.requestScopes(frames.first().id);
    QTRY_VERIFY_WITH_TIMEOUT(!scopes.isEmpty(), 10000);
    QCOMPARE(scopes.first().variablesReference, 10);

    QVector<Variable> variables;
    connect(&client, &DapClient::variablesReady, this,
            [&variables](int, const QVector<Variable>& value) { variables = value; });
    client.requestVariables(scopes.first().variablesReference);
    QTRY_VERIFY_WITH_TIMEOUT(!variables.isEmpty(), 10000);
    QCOMPARE(variables.first().name, QStringLiteral("x"));
    QCOMPARE(variables.first().value, QStringLiteral("42"));

    QSignalSpy terminated(&client, &DapClient::terminated);
    client.continueExecution(threadId);
    QTRY_VERIFY_WITH_TIMEOUT(terminated.count() > 0, 10000);

    client.disconnect();
}

QTEST_GUILESS_MAIN(TestDapClient)

#include "test_dap_client.moc"
