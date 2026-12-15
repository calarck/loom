// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AcpClient.h"

#include <QFile>
#include <QImage>
#include <QJsonValue>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace loom;

class TestAcpClient : public QObject
{
    Q_OBJECT

private slots:
    void promptPermissionAndFileRead();
    void resumeSession();
    void builtinAgents();
};

void TestAcpClient::builtinAgents()
{
    const QVector<AcpAgentConfig> agents = builtinAcpAgents();
    QVERIFY(!agents.isEmpty());
    QSet<QString> names;
    for (const AcpAgentConfig& agent : agents) {
        QVERIFY(!agent.name.isEmpty());
        QVERIFY(!agent.program.isEmpty());
        names.insert(agent.name);
    }
    QCOMPARE(names.size(), agents.size());

    // A known executable resolves, and an unknown name does not.
    QVERIFY(!resolveAcpExecutable(QStringLiteral(TEST_PYTHON_EXECUTABLE)).isEmpty());
    QVERIFY(resolveAcpExecutable(QStringLiteral("loom-missing-agent-for-test")).isEmpty());
}

void TestAcpClient::promptPermissionAndFileRead()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString filePath = dir.filePath(QStringLiteral("sample.py"));
    QFile file(filePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("print('hi')\n");
    file.close();

    const QString imagePath = dir.filePath(QStringLiteral("sample.png"));
    QImage image(2, 2, QImage::Format_ARGB32);
    image.fill(Qt::green);
    QVERIFY(image.save(imagePath));

    AcpAgentConfig config;
    config.id = QStringLiteral("mock");
    config.name = QStringLiteral("Mock Agent");
    config.program = QStringLiteral(TEST_PYTHON_EXECUTABLE);
    config.arguments = {QStringLiteral(TEST_FIXTURE_DIR "/mock_acp_agent.py"), filePath};
    config.workingDirectory = dir.path();

    AcpClient client;
    QSignalSpy ready(&client, &AcpClient::ready);
    QString error;
    QVERIFY2(client.start(config, &error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 10000);
    QVERIFY(client.isReady());

    QCOMPARE(client.availableModels().size(), 2);
    QCOMPARE(client.availableModes().size(), 2);
    QCOMPARE(client.availableThoughtLevels().size(), 3);
    QCOMPARE(client.currentModelId(), QStringLiteral("mock-model"));
    QCOMPARE(client.currentModeId(), QStringLiteral("mock-mode"));
    QCOMPARE(client.currentThoughtLevelId(), QStringLiteral("medium"));

    client.setModel(QStringLiteral("mock-model-2"));
    QTRY_COMPARE_WITH_TIMEOUT(client.currentModelId(), QStringLiteral("mock-model-2"), 5000);
    client.setMode(QStringLiteral("mock-mode-2"));
    QTRY_COMPARE_WITH_TIMEOUT(client.currentModeId(), QStringLiteral("mock-mode-2"), 5000);
    client.setThoughtLevel(QStringLiteral("high"));
    QTRY_COMPARE_WITH_TIMEOUT(client.currentThoughtLevelId(), QStringLiteral("high"), 5000);

    QSignalSpy messageChunks(&client, &AcpClient::messageChunk);
    QSignalSpy fileReads(&client, &AcpClient::fileRead);
    QSignalSpy promptFinished(&client, &AcpClient::promptFinished);
    QSignalSpy toolStarted(&client, &AcpClient::toolCallStarted);
    QSignalSpy toolUpdated(&client, &AcpClient::toolCallUpdated);

    QJsonValue permissionRequestId;
    QString permissionOption;
    connect(&client, &AcpClient::permissionRequested, this,
            [&](const QJsonValue& requestId, const QJsonObject&, const QJsonArray& options) {
                permissionRequestId = requestId;
                if (!options.isEmpty()) {
                    permissionOption = options.first().toObject().value(QStringLiteral("optionId")).toString();
                }
            });

    QVector<QJsonObject> subagentUpdates;
    connect(&client, &AcpClient::subagentUpdate, this,
            [&subagentUpdates](const QJsonObject& update) { subagentUpdates.append(update); });

    client.sendPrompt(QStringLiteral("hello"), {imagePath});
    QTRY_VERIFY_WITH_TIMEOUT(messageChunks.count() > 0, 10000);
    QStringList chunkTexts;
    for (const QList<QVariant>& arguments : messageChunks) {
        chunkTexts.append(arguments.at(0).toString());
    }
    QVERIFY2(chunkTexts.contains(QStringLiteral("images:1")), qPrintable(chunkTexts.join(QStringLiteral(" | "))));
    QTRY_VERIFY_WITH_TIMEOUT(subagentUpdates.size() >= 3, 10000);
    QCOMPARE(subagentUpdates.first().value(QStringLiteral("sessionUpdate")).toString(),
             QStringLiteral("subagent_started"));
    QTRY_VERIFY_WITH_TIMEOUT(!permissionRequestId.isUndefined(), 10000);
    QCOMPARE(permissionOption, QStringLiteral("allow_once"));

    client.respondPermission(permissionRequestId, permissionOption);

    QTRY_VERIFY_WITH_TIMEOUT(fileReads.count() > 0, 10000);
    QCOMPARE(fileReads.at(0).at(0).toString(), filePath);
    QTRY_VERIFY_WITH_TIMEOUT(toolStarted.count() > 0, 10000);
    QCOMPARE(toolStarted.first().at(0).toString(), QStringLiteral("call-1"));
    QCOMPARE(toolStarted.first().at(1).toString(), QStringLiteral("Edit sample"));
    QTRY_VERIFY_WITH_TIMEOUT(toolUpdated.count() > 0, 10000);
    QCOMPARE(toolUpdated.first().at(0).toString(), QStringLiteral("call-1"));
    QCOMPARE(toolUpdated.first().at(2).toString(), QStringLiteral("completed"));
    QTRY_VERIFY_WITH_TIMEOUT(promptFinished.count() > 0, 10000);
    QCOMPARE(promptFinished.at(0).at(0).toString(), QStringLiteral("end_turn"));
    QTRY_VERIFY_WITH_TIMEOUT(messageChunks.count() > 1, 10000);

    client.stop();
}

void TestAcpClient::resumeSession()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    AcpAgentConfig config;
    config.id = QStringLiteral("mock");
    config.name = QStringLiteral("Mock Agent");
    config.program = QStringLiteral(TEST_PYTHON_EXECUTABLE);
    config.arguments = {QStringLiteral(TEST_FIXTURE_DIR "/mock_acp_agent.py")};
    config.workingDirectory = dir.path();

    AcpClient client;
    client.setResumeSessionId(QStringLiteral("mock-session"));

    QSignalSpy ready(&client, &AcpClient::ready);
    QString error;
    QVERIFY2(client.start(config, &error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 10000);
    QCOMPARE(client.sessionId(), QStringLiteral("mock-session"));
    QVERIFY(client.canLoadSession());

    client.stop();
}

QTEST_GUILESS_MAIN(TestAcpClient)

#include "test_acp_client.moc"
