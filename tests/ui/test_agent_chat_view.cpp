// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AgentChatView.h"

#include <QLabel>
#include <QtTest/QtTest>

using namespace loom;

class TestAgentChatView : public QObject
{
    Q_OBJECT

private slots:
    void toolCallUpdatesInPlace();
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

QTEST_MAIN(TestAgentChatView)
#include "test_agent_chat_view.moc"
