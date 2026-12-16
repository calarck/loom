// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AgentChatView.h"

#include <QFrame>
#include <QLabel>
#include <QtTest/QtTest>

using namespace loom;

class TestAgentChatView : public QObject
{
    Q_OBJECT

private slots:
    void toolCallUpdatesInPlace();
    void userMessageStaysCompact();
    void streamedChunksAreCoalesced();
    void finishThoughtFlushesPendingChunks();
};

void TestAgentChatView::toolCallUpdatesInPlace()
{
    AgentChatView view;
    view.addToolCall(QStringLiteral("call-1"), QStringLiteral("Edit sample"), QStringLiteral("edit · pending"));

    QList<QLabel*> labels = view.findChildren<QLabel*>(QStringLiteral("ChatTool"));
    QCOMPARE(labels.size(), 1);
    QVERIFY(labels.first()->text().contains(QStringLiteral("Edit sample")));

    // Most agents send updates with only the id and the new status, so the
    // existing row must be reused instead of appending a title-less line.
    view.addToolCall(QStringLiteral("call-1"), QString(), QStringLiteral("completed"));
    labels = view.findChildren<QLabel*>(QStringLiteral("ChatTool"));
    QCOMPARE(labels.size(), 1);
    QVERIFY(labels.first()->text().contains(QStringLiteral("Edit sample")));
    QVERIFY(labels.first()->text().contains(QStringLiteral("completed")));
    QVERIFY(!labels.first()->text().contains(QStringLiteral("pending")));

    // A different call keeps its own row.
    view.addToolCall(QStringLiteral("call-2"), QStringLiteral("Run tests"), QStringLiteral("execute · pending"));
    QCOMPARE(view.findChildren<QLabel*>(QStringLiteral("ChatTool")).size(), 2);
}

void TestAgentChatView::userMessageStaysCompact()
{
    AgentChatView view;
    view.resize(480, 720);
    view.show();
    QTest::qWait(50);

    view.addUserMessage(QStringLiteral("hello"));
    QCoreApplication::processEvents();

    // The bubble must hug its text instead of absorbing the free vertical
    // space of the conversation view.
    auto* bubble = view.findChild<QFrame*>(QStringLiteral("ChatUserBubble"));
    QVERIFY(bubble != nullptr);
    QVERIFY2(bubble->height() < 120, qPrintable(QString::number(bubble->height())));
}

void TestAgentChatView::streamedChunksAreCoalesced()
{
    AgentChatView view;
    view.resize(480, 720);
    view.show();

    view.appendAgentChunk(QStringLiteral("hello "));
    view.appendAgentChunk(QStringLiteral("world"));

    auto* label = view.findChild<QLabel*>(QStringLiteral("ChatAgentText"));
    QVERIFY(label != nullptr);
    // Chunks are batched; the label must not be laid out once per chunk.
    QCOMPARE(label->text(), QString());

    QTest::qWait(150);
    QCOMPARE(label->text(), QStringLiteral("hello world"));
}

void TestAgentChatView::finishThoughtFlushesPendingChunks()
{
    AgentChatView view;
    view.appendThoughtChunk(QStringLiteral("step 1"));
    view.finishThought();

    auto* label = view.findChild<QLabel*>(QStringLiteral("ChatThought"));
    QVERIFY(label != nullptr);
    // The row survives the prune, so the pending text must have been flushed.
    QCOMPARE(label->text(), QStringLiteral("step 1"));
}

QTEST_MAIN(TestAgentChatView)
#include "test_agent_chat_view.moc"
