// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AcpClient.h"
#include "acp/AgentTaskStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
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
    void newSessionReusesAgentProcess();
    void newSessionUsesRequestedWorkingDirectory();
    void agentPathIncludesExecutableDirectory();
    void ignoresUpdatesFromOtherSessions();
    void clearedSessionDropsLatePromptResult();
    void listSessions();
    void agentTaskStore();
    void agentTaskStoreMigratesLegacyJson();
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

    bool hasClaude = false;
    for (const AcpAgentConfig& agent : agents) {
        if (agent.id == QStringLiteral("claude")) {
            hasClaude = true;
            QCOMPARE(agent.name, QStringLiteral("Claude Code"));
            QCOMPARE(agent.program, QStringLiteral("claude-code-acp"));
            QVERIFY(agent.arguments.isEmpty());
        }
    }
    QVERIFY(hasClaude);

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

void TestAcpClient::newSessionReusesAgentProcess()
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
    QSignalSpy ready(&client, &AcpClient::ready);
    QString error;
    QVERIFY2(client.start(config, &error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(ready.count() == 1, 10000);
    QVERIFY(client.isInitialized());
    QCOMPARE(client.sessionId(), QStringLiteral("mock-session-1"));

    // Starting another session on the same process keeps the agent (and its
    // MCP connections) alive instead of launching a second process.
    client.startNewSession();
    QTRY_VERIFY_WITH_TIMEOUT(ready.count() == 2, 10000);
    QVERIFY(client.isReady());
    QCOMPARE(client.sessionId(), QStringLiteral("mock-session-2"));

    client.stop();
    QVERIFY(!client.isInitialized());
}

void TestAcpClient::newSessionUsesRequestedWorkingDirectory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString first = dir.filePath(QStringLiteral("first"));
    const QString second = dir.filePath(QStringLiteral("second"));
    QVERIFY(QDir().mkpath(first));
    QVERIFY(QDir().mkpath(second));

    AcpAgentConfig config;
    config.id = QStringLiteral("mock");
    config.name = QStringLiteral("Mock Agent");
    config.program = QStringLiteral(TEST_PYTHON_EXECUTABLE);
    config.arguments = {QStringLiteral(TEST_FIXTURE_DIR "/mock_acp_agent.py")};
    config.workingDirectory = first;

    AcpClient client;
    QSignalSpy ready(&client, &AcpClient::ready);
    QSignalSpy chunks(&client, &AcpClient::messageChunk);
    QString error;
    QVERIFY2(client.start(config, &error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(ready.count() == 1, 10000);
    QCOMPARE(client.sessionId(), QStringLiteral("mock-session-1"));

    // A second task with its own worktree directory reuses the same agent
    // process and passes the directory with session/new.
    client.startNewSession(second);
    QTRY_VERIFY_WITH_TIMEOUT(ready.count() == 2, 10000);
    QCOMPARE(client.sessionId(), QStringLiteral("mock-session-2"));

    client.sendPrompt(QStringLiteral("where"));
    QTRY_VERIFY_WITH_TIMEOUT(chunks.count() > 0, 10000);
    QCOMPARE(chunks.first().at(0).toString(), QStringLiteral("cwd:") + second);
    client.stop();
}

void TestAcpClient::agentPathIncludesExecutableDirectory()
{
#ifdef Q_OS_WIN
    QSKIP("Requires a Unix-like Python runtime layout");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    AcpAgentConfig config;
    config.id = QStringLiteral("mock");
    config.name = QStringLiteral("Mock Agent");
    config.program = QStringLiteral(TEST_PYTHON_EXECUTABLE);
    config.arguments = {QStringLiteral(TEST_FIXTURE_DIR "/mock_acp_agent.py")};
    config.workingDirectory = dir.path();

    // A GUI-launched Loom can have a PATH without the directory that holds
    // the agent's runtime (for example nvm's node/npx). The agent and the MCP
    // servers it spawns must still find it.
    struct PathGuard
    {
        QByteArray value;
        ~PathGuard() { qputenv("PATH", value); }
    } guard{qgetenv("PATH")};
    qputenv("PATH", "/bin");
    const QString executable = resolveAcpExecutable(QStringLiteral(TEST_PYTHON_EXECUTABLE));
    QVERIFY(!executable.isEmpty());

    AcpClient client;
    QSignalSpy ready(&client, &AcpClient::ready);
    QSignalSpy chunks(&client, &AcpClient::messageChunk);
    QString error;
    QVERIFY2(client.start(config, &error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(ready.count() == 1, 10000);

    client.sendPrompt(QStringLiteral("path"));
    QTRY_VERIFY_WITH_TIMEOUT(chunks.count() > 0, 10000);
    const QString executableDirectory = QFileInfo(executable).absolutePath();
    const QStringList entries = chunks.first().at(0).toString().split(QDir::listSeparator(), Qt::SkipEmptyParts);
    QCOMPARE(entries.first(), executableDirectory);
    client.stop();
#endif
}

void TestAcpClient::ignoresUpdatesFromOtherSessions()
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
    QSignalSpy ready(&client, &AcpClient::ready);
    QSignalSpy chunks(&client, &AcpClient::messageChunk);
    QString error;
    QVERIFY2(client.start(config, &error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(ready.count() == 1, 10000);

    client.sendPrompt(QStringLiteral("stale"));
    QTRY_VERIFY_WITH_TIMEOUT(!chunks.isEmpty(), 10000);
    QCOMPARE(chunks.at(0).at(0).toString(), QStringLiteral("fresh"));
    QStringList texts;
    for (const QList<QVariant>& arguments : chunks) {
        texts.append(arguments.at(0).toString());
    }
    QVERIFY(!texts.contains(QStringLiteral("from old session")));
    client.stop();
}

void TestAcpClient::clearedSessionDropsLatePromptResult()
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
    QSignalSpy ready(&client, &AcpClient::ready);
    QSignalSpy finished(&client, &AcpClient::promptFinished);
    QJsonValue permissionId;
    QString optionId;
    connect(&client, &AcpClient::permissionRequested, this,
            [&](const QJsonValue& requestId, const QJsonObject&, const QJsonArray& options) {
                permissionId = requestId;
                if (!options.isEmpty()) {
                    optionId = options.first().toObject().value(QStringLiteral("optionId")).toString();
                }
            });
    QString error;
    QVERIFY2(client.start(config, &error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(ready.count() == 1, 10000);

    client.sendPrompt(QStringLiteral("hello"));
    QTRY_VERIFY_WITH_TIMEOUT(!permissionId.isUndefined(), 10000);
    // Switching tasks detaches the old session; its completion must not be
    // delivered as the result of the task now shown.
    client.clearSession();
    QVERIFY(!client.isReady());
    client.respondPermission(permissionId, optionId);
    QTest::qWait(200);
    QCOMPARE(finished.count(), 0);
    client.stop();
}

void TestAcpClient::listSessions()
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
    QSignalSpy listed(&client, &AcpClient::sessionsListed);
    QString error;
    QVERIFY2(client.start(config, &error), qPrintable(error));
    // Like the import UI: ask before initialize has completed.
    client.requestSessionList(dir.path());

    QTRY_VERIFY_WITH_TIMEOUT(listed.count() > 0, 10000);
    QVERIFY(client.canListSessions());
    const QJsonArray sessions = listed.at(0).at(0).toJsonArray();
    QCOMPARE(sessions.size(), 1);
    const QJsonObject session = sessions.at(0).toObject();
    QCOMPARE(session.value(QStringLiteral("sessionId")).toString(), QStringLiteral("mock-session-2"));
    QCOMPARE(session.value(QStringLiteral("cwd")).toString(), dir.path());

    client.stop();
}

void TestAcpClient::agentTaskStore()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString projectA = dir.filePath(QStringLiteral("project-a"));
    const QString projectB = dir.filePath(QStringLiteral("project-b"));
    QVERIFY(QDir().mkpath(projectA));
    QVERIFY(QDir().mkpath(projectB));
    const QString database = dir.filePath(QStringLiteral("agent-tasks.db"));

    AgentTask task;
    task.id = QStringLiteral("task-1");
    task.name = QStringLiteral("Test task");
    task.agentName = QStringLiteral("Mock Agent");
    task.workingDirectory = projectA;
    task.sessionId = QStringLiteral("session-1");
    task.status = QStringLiteral("ready");
    task.createdAt = QDateTime::currentDateTimeUtc();
    task.updatedAt = task.createdAt;
    task.modelId = QStringLiteral("mock-model");
    task.modeId = QStringLiteral("mock-mode");
    task.thoughtLevelId = QStringLiteral("medium");
    task.availableModels = QJsonArray{
        QJsonObject{{QStringLiteral("modelId"), QStringLiteral("mock-model")},
                    {QStringLiteral("name"), QStringLiteral("Mock Model")}},
    };
    task.availableModes = QJsonArray{
        QJsonObject{{QStringLiteral("modeId"), QStringLiteral("mock-mode")},
                    {QStringLiteral("name"), QStringLiteral("Mock Mode")}},
    };
    task.availableThoughtLevels = QJsonArray{
        QJsonObject{{QStringLiteral("levelId"), QStringLiteral("medium")},
                    {QStringLiteral("name"), QStringLiteral("Medium")}},
    };
    task.agentOptionsCached = true;
    task.messages.append(AgentTaskMessage{QStringLiteral("user"), QStringLiteral("hello"), task.createdAt});
    task.messages.append(AgentTaskMessage{QStringLiteral("thought"), QStringLiteral("thinking"), task.createdAt});

    {
        AgentTaskStore store(projectA, database);
        QVERIFY(store.save(task));
        QCOMPARE(store.loadAll().size(), 1);
    }

    // Another project sharing the database does not see the task.
    {
        AgentTaskStore other(projectB, database);
        QVERIFY(other.loadAll().isEmpty());
    }

    // The data survives reopening, and removal is project scoped.
    {
        AgentTaskStore store(projectA, database);
        const QVector<AgentTask> loaded = store.loadAll();
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().id, QStringLiteral("task-1"));
        QCOMPARE(loaded.first().messages.first().text, QStringLiteral("hello"));
        QCOMPARE(loaded.first().messages.at(1).role, QStringLiteral("thought"));
        QCOMPARE(loaded.first().messages.at(1).text, QStringLiteral("thinking"));
        QCOMPARE(loaded.first().modelId, QStringLiteral("mock-model"));
        QCOMPARE(loaded.first().modeId, QStringLiteral("mock-mode"));
        QCOMPARE(loaded.first().thoughtLevelId, QStringLiteral("medium"));
        QCOMPARE(loaded.first().availableModels.size(), 1);
        QCOMPARE(loaded.first().availableModes.size(), 1);
        QCOMPARE(loaded.first().availableThoughtLevels.size(), 1);
        QVERIFY(loaded.first().agentOptionsCached);
        QVERIFY(store.remove(QStringLiteral("task-1")));
        QVERIFY(store.loadAll().isEmpty());
    }
}

void TestAcpClient::agentTaskStoreMigratesLegacyJson()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString project = dir.filePath(QStringLiteral("project"));
    const QString legacy = project + QStringLiteral("/.loom/agent/tasks");
    QVERIFY(QDir().mkpath(legacy));

    const auto writeTask = [&legacy](const QString& id) {
        AgentTask task;
        task.id = id;
        task.name = id;
        task.status = QStringLiteral("ready");
        task.createdAt = QDateTime::currentDateTimeUtc();
        task.updatedAt = task.createdAt;
        QFile file(legacy + QLatin1Char('/') + id + QStringLiteral(".json"));
        if (!file.open(QIODevice::WriteOnly)) {
            return false;
        }
        file.write(QJsonDocument(task.toJson()).toJson());
        return true;
    };
    QVERIFY(writeTask(QStringLiteral("legacy-task")));

    const QString database = dir.filePath(QStringLiteral("agent-tasks.db"));
    {
        AgentTaskStore store(project, database);
        const QVector<AgentTask> loaded = store.loadAll();
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().id, QStringLiteral("legacy-task"));
    }

    // The import runs once: a file added afterwards is not picked up again.
    QVERIFY(writeTask(QStringLiteral("late-task")));
    {
        AgentTaskStore store(project, database);
        QCOMPARE(store.loadAll().size(), 1);
    }
}

QTEST_GUILESS_MAIN(TestAcpClient)

#include "test_acp_client.moc"
