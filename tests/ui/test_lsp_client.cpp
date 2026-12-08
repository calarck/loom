// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "lsp/LspClient.h"

#include <QFile>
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
    config.program = QStringLiteral("python3");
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

QTEST_GUILESS_MAIN(TestLspClient)

#include "test_lsp_client.moc"
