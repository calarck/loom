// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "lsp/JsonRpcTransport.h"
#include "lsp/LanguageServerInstaller.h"
#include "lsp/LspClient.h"
#include "lsp/LspManager.h"
#include "settings/Settings.h"

#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

Q_DECLARE_METATYPE(loom::Diagnostic)
Q_DECLARE_METATYPE(loom::CompletionItem)
Q_DECLARE_METATYPE(QVector<loom::Diagnostic>)
Q_DECLARE_METATYPE(QVector<loom::CompletionItem>)

using namespace loom;

class TestLspClient : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void fullSession();
    void missingServerIsReported();
    void disabledLanguageIsNotStarted();
    void typescriptDisabledByJavascriptSetting();
    void serverLanguagesGroupJavaScriptAndTypeScript();
    void javascriptAndTypescriptShareOneServer();
    void installerDetectsExecutableInPath();
    void shebangInterpreterFromExtraSearchPath();
    void pythonInterpreterIsSentToServer();
};

void TestLspClient::initTestCase()
{
    qRegisterMetaType<QVector<Diagnostic>>();
    qRegisterMetaType<QVector<CompletionItem>>();
}

void TestLspClient::fullSession()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString filePath = dir.filePath(QStringLiteral("sample.py"));
    QFile file(filePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("abc\n");
    file.close();

    LspServerConfig config;
    config.languageId = QStringLiteral("python");
    config.displayName = QStringLiteral("mock");
    config.program = QStringLiteral(TEST_PYTHON_EXECUTABLE);
    config.arguments = {QStringLiteral(TEST_FIXTURE_DIR "/mock_lsp.py")};
    config.rootPath = dir.path();

    LspClient client(config);
    QSignalSpy initialized(&client, &LspClient::initialized);
    QString error;
    QVERIFY2(client.start(&error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(initialized.count() > 0, 10000);
    QCOMPARE(initialized.at(0).at(0).toBool(), true);
    QVERIFY(client.isReady());

    QSignalSpy diagnostics(&client, &LspClient::diagnosticsReady);
    client.openDocument(filePath, QStringLiteral("abc\n"));
    QTRY_VERIFY_WITH_TIMEOUT(diagnostics.count() > 0, 10000);
    const auto diagnosticsList = diagnostics.at(0).at(1).value<QVector<Diagnostic>>();
    QCOMPARE(diagnosticsList.size(), 1);
    QCOMPARE(diagnosticsList.first().message, QStringLiteral("mock error"));

    QSignalSpy completion(&client, &LspClient::completionReady);
    QSignalSpy logMessages(&client, &LspClient::logMessage);
    client.requestCompletion(filePath, 0, 1);
    client.requestCompletion(filePath, 0, 2);
    QTRY_VERIFY_WITH_TIMEOUT(completion.count() > 0, 10000);
    const auto completionItems = completion.at(0).at(1).value<QVector<CompletionItem>>();
    QCOMPARE(completionItems.size(), 1);
    QCOMPARE(completionItems.first().label, QStringLiteral("mockItem"));

    bool cancelled = false;
    for (const QList<QVariant>& arguments : logMessages) {
        if (arguments.at(0).toString().contains(QStringLiteral("cancelled"))) {
            cancelled = true;
        }
    }
    QVERIFY(cancelled);

    QSignalSpy definition(&client, &LspClient::definitionReady);
    client.requestDefinition(filePath, 0, 1);
    QTRY_VERIFY_WITH_TIMEOUT(definition.count() > 0, 10000);
    QCOMPARE(definition.at(0).at(1).toInt(), 2);
    QCOMPARE(definition.at(0).at(2).toInt(), 4);

    QSignalSpy hover(&client, &LspClient::hoverReady);
    client.requestHover(filePath, 0, 1);
    QTRY_VERIFY_WITH_TIMEOUT(hover.count() > 0, 10000);
    QCOMPARE(hover.at(0).at(1).toString(), QStringLiteral("**mock hover**"));

    QVector<DocumentSymbol> symbols;
    connect(&client, &LspClient::documentSymbolsReady, this,
            [&symbols](const QString&, const QVector<DocumentSymbol>& value) { symbols = value; });
    client.requestDocumentSymbols(filePath);
    QTRY_VERIFY_WITH_TIMEOUT(!symbols.isEmpty(), 10000);
    QCOMPARE(symbols.first().name, QStringLiteral("mockFunction"));
    QCOMPARE(symbols.first().kind, QStringLiteral("Function"));

    QVector<WorkspaceSymbol> workspaceSymbols;
    connect(&client, &LspClient::workspaceSymbolsReady, this,
            [&workspaceSymbols](const QVector<WorkspaceSymbol>& value) { workspaceSymbols = value; });
    client.requestWorkspaceSymbols(QStringLiteral("mock"));
    QTRY_VERIFY_WITH_TIMEOUT(!workspaceSymbols.isEmpty(), 10000);
    QCOMPARE(workspaceSymbols.first().name, QStringLiteral("mockSymbol"));
    QCOMPARE(workspaceSymbols.first().location.line, 1);

    client.shutdown();
}

void TestLspClient::missingServerIsReported()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());

    const QString filePath = project.filePath(QStringLiteral("sample.py"));
    QFile file(filePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("print(1)\n");
    file.close();

    const QByteArray oldPath = qgetenv("PATH");
    QTemporaryDir emptyPath;
    QVERIFY(emptyPath.isValid());
    qputenv("PATH", emptyPath.path().toLocal8Bit());

    const Settings savedSettings = SettingsService::instance().settings();
    Settings settings = savedSettings;
    settings.lspServerOverrides.clear();
    SettingsService::instance().setSettings(settings);

    {
        LspManager manager;
        manager.setWorkspaceRoot(project.path());
        QSignalSpy missing(&manager, &LspManager::languageServerMissing);

        manager.documentOpened(filePath, QStringLiteral("print(1)\n"));
        QCOMPARE(missing.count(), 1);
        QCOMPARE(missing.at(0).at(1).toString(), QStringLiteral("python"));
        QVERIFY(manager.isServerMissing(filePath));

        manager.documentClosed(filePath);
        QVERIFY(!manager.isServerMissing(filePath));
    }

    SettingsService::instance().setSettings(savedSettings);
    qputenv("PATH", oldPath);
}

void TestLspClient::disabledLanguageIsNotStarted()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());

    const QString filePath = project.filePath(QStringLiteral("sample.py"));
    QFile file(filePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("print(1)\n");
    file.close();

    const QByteArray oldPath = qgetenv("PATH");
    QTemporaryDir emptyPath;
    QVERIFY(emptyPath.isValid());
    qputenv("PATH", emptyPath.path().toLocal8Bit());

    const Settings savedSettings = SettingsService::instance().settings();
    Settings settings = savedSettings;
    settings.lspServerOverrides.clear();
    settings.disabledLspLanguages = {QStringLiteral("python")};
    SettingsService::instance().setSettings(settings);

    {
        LspManager manager;
        manager.setWorkspaceRoot(project.path());
        QSignalSpy missing(&manager, &LspManager::languageServerMissing);

        manager.documentOpened(filePath, QStringLiteral("print(1)\n"));
        QCOMPARE(missing.count(), 0);
        QCOMPARE(manager.statusForPath(filePath), QStringLiteral("LSP: off"));
        QVERIFY(manager.activeLanguages().contains(QStringLiteral("python")));

        Settings reenabled = settings;
        reenabled.disabledLspLanguages.clear();
        SettingsService::instance().setSettings(reenabled);
        manager.setLanguageEnabled(QStringLiteral("python"), true);
        QCOMPARE(missing.count(), 1);
    }

    SettingsService::instance().setSettings(savedSettings);
    qputenv("PATH", oldPath);
}

void TestLspClient::typescriptDisabledByJavascriptSetting()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());

    const QString filePath = project.filePath(QStringLiteral("sample.ts"));
    QFile file(filePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("const value = 1;\n");
    file.close();

    const QByteArray oldPath = qgetenv("PATH");
    QTemporaryDir emptyPath;
    QVERIFY(emptyPath.isValid());
    qputenv("PATH", emptyPath.path().toLocal8Bit());

    const Settings savedSettings = SettingsService::instance().settings();
    Settings settings = savedSettings;
    settings.lspServerOverrides.clear();
    settings.disabledLspLanguages = {QStringLiteral("javascript")};
    SettingsService::instance().setSettings(settings);

    {
        LspManager manager;
        manager.setWorkspaceRoot(project.path());
        QSignalSpy missing(&manager, &LspManager::languageServerMissing);

        manager.documentOpened(filePath, QStringLiteral("const value = 1;\n"));
        QCOMPARE(missing.count(), 0);
        QCOMPARE(manager.statusForPath(filePath), QStringLiteral("LSP: off"));
        QVERIFY(manager.activeLanguages().contains(QStringLiteral("typescript")));

        Settings reenabled = settings;
        reenabled.disabledLspLanguages.clear();
        SettingsService::instance().setSettings(reenabled);
        manager.setLanguageEnabled(QStringLiteral("javascript"), true);
        QCOMPARE(missing.count(), 1);
        QCOMPARE(missing.at(0).at(1).toString(), QStringLiteral("typescript"));
    }

    SettingsService::instance().setSettings(savedSettings);
    qputenv("PATH", oldPath);
}

void TestLspClient::serverLanguagesGroupJavaScriptAndTypeScript()
{
    const QStringList jsTs{QStringLiteral("javascript"), QStringLiteral("typescript")};
    QCOMPARE(LspManager::serverLanguageIds(QStringLiteral("javascript")), jsTs);
    QCOMPARE(LspManager::serverLanguageIds(QStringLiteral("typescript")), jsTs);
    QCOMPARE(LspManager::serverLanguageIds(QStringLiteral("python")), QStringList{QStringLiteral("python")});
}

void TestLspClient::javascriptAndTypescriptShareOneServer()
{
#ifdef Q_OS_WIN
    QSKIP("Relies on POSIX shell scripts for the fake server");
#endif
    QTemporaryDir project;
    QTemporaryDir bin;
    QVERIFY(project.isValid());
    QVERIFY(bin.isValid());

    const QString jsPath = project.filePath(QStringLiteral("sample.js"));
    const QString tsPath = project.filePath(QStringLiteral("sample.ts"));
    for (const QString& path : {jsPath, tsPath}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("const value = 1;\n");
    }

    QTemporaryDir nodeDir;
    QVERIFY(nodeDir.isValid());
    const QString fakeNode = nodeDir.filePath(QStringLiteral("node"));
    QFile nodeFile(fakeNode);
    QVERIFY(nodeFile.open(QIODevice::WriteOnly));
    nodeFile.write("#!/bin/sh\n");
    nodeFile.close();
    QVERIFY(nodeFile.setPermissions(nodeFile.permissions() | QFileDevice::ExeOwner));

    // Count how often the language server process is started and which node
    // executable the server sees on PATH.
    const QString startLog = bin.filePath(QStringLiteral("starts.log"));
    const QString server = bin.filePath(QStringLiteral("counting-lsp"));
    QFile serverFile(server);
    QVERIFY(serverFile.open(QIODevice::WriteOnly));
    serverFile.write(QStringLiteral("#!/bin/sh\necho start $$ >> '%1'\necho node $(command -v node) >> '%1'\n"
                                    "exec python3 '%2'\n")
                         .arg(startLog, QStringLiteral(TEST_FIXTURE_DIR "/mock_lsp.py"))
                         .toUtf8());
    serverFile.close();
    QVERIFY(serverFile.setPermissions(serverFile.permissions() | QFileDevice::ExeOwner));

    const auto logText = [&startLog]() {
        QFile log(startLog);
        if (!log.open(QIODevice::ReadOnly)) {
            return QString();
        }
        return QString::fromUtf8(log.readAll());
    };
    const auto startCount = [&logText]() {
        int count = 0;
        for (const QString& line : logText().split(QLatin1Char('\n'))) {
            if (line.startsWith(QStringLiteral("start "))) {
                ++count;
            }
        }
        return count;
    };

    const Settings savedSettings = SettingsService::instance().settings();
    Settings settings = savedSettings;
    settings.lspServerOverrides.clear();
    settings.lspServerOverrides.insert(QStringLiteral("javascript"), server);
    settings.lspServerOverrides.insert(QStringLiteral("typescript"), server);
    settings.disabledLspLanguages.clear();
    settings.projectNodeVersions.insert(QFileInfo(project.path()).canonicalFilePath(), fakeNode);
    SettingsService::instance().setSettings(settings);

    {
        LspManager manager;
        manager.setWorkspaceRoot(project.path());
        QSignalSpy missing(&manager, &LspManager::languageServerMissing);
        QSignalSpy logs(&manager, &LspManager::logMessage);

        manager.documentOpened(jsPath, QStringLiteral("const value = 1;\n"));
        manager.documentOpened(tsPath, QStringLiteral("const value = 1;\n"));

        QTRY_VERIFY_WITH_TIMEOUT(startCount() >= 1, 10000);
        QTest::qWait(500);
        QCOMPARE(startCount(), 1);
        QCOMPARE(missing.count(), 0);
        QVERIFY(logText().contains(QStringLiteral("node ") + fakeNode));

        const auto loggedMessages = [&logs]() {
            QStringList messages;
            for (const QList<QVariant>& arguments : logs) {
                messages.append(arguments.at(0).toString());
            }
            return messages;
        };

        // The TypeScript server gets an explicit 2 GB heap limit.
        QTRY_VERIFY_WITH_TIMEOUT(loggedMessages().contains(QStringLiteral("tsMemory=2048")), 10000);

        // Both documents share the server but keep their own language id.
        QTRY_VERIFY_WITH_TIMEOUT(loggedMessages().contains(QStringLiteral("opened javascript")), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(loggedMessages().contains(QStringLiteral("opened typescript")), 10000);

        manager.documentClosed(jsPath);
        manager.documentClosed(tsPath);
    }

    SettingsService::instance().setSettings(savedSettings);
}

void TestLspClient::installerDetectsExecutableInPath()
{
    QTemporaryDir bin;
    QVERIFY(bin.isValid());

#ifdef Q_OS_WIN
    const QString executableName = QStringLiteral("basedpyright-langserver.exe");
#else
    const QString executableName = QStringLiteral("basedpyright-langserver");
#endif
    const QString executable = bin.filePath(executableName);
    QFile file(executable);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("#!/bin/sh\n");
    file.close();
    QVERIFY(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));

    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", bin.path().toLocal8Bit() + QDir::listSeparator().toLatin1() + oldPath);
    QCOMPARE(LanguageServerInstaller::detectedExecutable(QStringLiteral("python")), executable);
    qputenv("PATH", oldPath);
}

void TestLspClient::shebangInterpreterFromExtraSearchPath()
{
#ifdef Q_OS_WIN
    QSKIP("Shebang scripts cannot be executed directly on Windows");
#endif
    QTemporaryDir project;
    QTemporaryDir extra;
    QVERIFY(project.isValid());
    QVERIFY(extra.isValid());

    // A tiny interpreter that just echoes its argument back.
    const QString interpreter = extra.filePath(QStringLiteral("loom-test-interpreter"));
    QVERIFY(QFile::copy(QStringLiteral("/bin/cat"), interpreter));
    QFile interpreterFile(interpreter);
    QVERIFY(interpreterFile.setPermissions(interpreterFile.permissions() | QFileDevice::ExeOwner));

    const QString server = project.filePath(QStringLiteral("fake-langserver"));
    QFile serverFile(server);
    QVERIFY(serverFile.open(QIODevice::WriteOnly));
    serverFile.write("#!/usr/bin/env loom-test-interpreter\n");
    serverFile.close();
    QVERIFY(serverFile.setPermissions(serverFile.permissions() | QFileDevice::ExeOwner));

    JsonRpcTransport transport;
    transport.setExtraSearchPaths({extra.path()});
    QSignalSpy started(&transport, &JsonRpcTransport::started);
    QString error;
    QVERIFY2(transport.start(server, {}, project.path(), &error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(started.count() > 0, 10000);
}

void TestLspClient::pythonInterpreterIsSentToServer()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    LspServerConfig config;
    config.languageId = QStringLiteral("python");
    config.displayName = QStringLiteral("mock");
    config.program = QStringLiteral(TEST_PYTHON_EXECUTABLE);
    config.arguments = {QStringLiteral(TEST_FIXTURE_DIR "/mock_lsp.py")};
    config.pythonInterpreter = QStringLiteral("/opt/mock/python");
    config.rootPath = dir.path();

    LspClient client(config);
    QSignalSpy initialized(&client, &LspClient::initialized);
    QString reportedPath;
    connect(&client, &LspClient::logMessage, this, [&reportedPath](const QString& message) {
        if (message.startsWith(QStringLiteral("pythonPath="))) {
            reportedPath = message.mid(QStringLiteral("pythonPath=").size());
        }
    });

    QString error;
    QVERIFY2(client.start(&error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(initialized.count() > 0, 10000);
    QTRY_COMPARE_WITH_TIMEOUT(reportedPath, QStringLiteral("/opt/mock/python"), 10000);
    client.shutdown();
}

QTEST_GUILESS_MAIN(TestLspClient)

#include "test_lsp_client.moc"
