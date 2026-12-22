// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AgentChatView.h"

#include <QApplication>
#include <QClipboard>
#include <QFrame>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QToolButton>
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
    void longTokenWrapsInsteadOfWideningConversation();
    void userMessageStaysVisibleAfterLongAgentToken();
    void rowsStayCompactWithoutLargeGaps();
    void thoughtContentIsCollapsedAndToggles();
    void replayedThoughtIsShownCollapsed();
    void runCommandCardShowsAndCopiesCommand();
    void editToolCallIsCollapsedByDefault();
};

void TestAgentChatView::rowsStayCompactWithoutLargeGaps()
{
    AgentChatView view;
    view.resize(381, 500);
    view.show();
    QTest::qWait(50);

    view.addAgentMessage(QStringLiteral("配置里模型格式为 opencode-go/<model-id>\n更多文字\n再一行"));
    view.addNotice(QStringLiteral("[turn finished: end_turn]"));
    view.addUserMessage(QStringLiteral("需要在cn.bing.com下才能搜索"));
    view.appendThoughtChunk(QStringLiteral("The user says searches only work under cn.bing.com."));
    view.finishThought();
    view.addNotice(QStringLiteral("[turn finished: end_turn]"));
    QTest::qWait(100);

    auto* agentText = view.findChild<QLabel*>(QStringLiteral("ChatAgentText"));
    auto* bubble = view.findChild<QFrame*>(QStringLiteral("ChatUserBubble"));
    auto* thoughtHeader = view.findChild<QToolButton*>(QStringLiteral("ChatThoughtHeader"));
    const QList<QLabel*> notices = view.findChildren<QLabel*>(QStringLiteral("ChatNotice"));
    QVERIFY(agentText != nullptr);
    QVERIFY(bubble != nullptr);
    QVERIFY(thoughtHeader != nullptr);
    QVERIFY(notices.size() >= 2);

    const auto topOf = [&view](QWidget* widget) { return widget->mapTo(view.widget(), QPoint(0, 0)).y(); };
    const auto bottomOf = [&view](QWidget* widget) {
        return widget->mapTo(view.widget(), QPoint(0, widget->height())).y();
    };

    QVERIFY2(topOf(notices.at(0)) - bottomOf(agentText) < 30,
             qPrintable(QString::number(topOf(notices.at(0)) - bottomOf(agentText))));
    QVERIFY2(topOf(bubble) - bottomOf(notices.at(0)) < 30,
             qPrintable(QString::number(topOf(bubble) - bottomOf(notices.at(0)))));
    QVERIFY2(topOf(thoughtHeader) - bottomOf(bubble) < 30,
             qPrintable(QString::number(topOf(thoughtHeader) - bottomOf(bubble))));
}

void TestAgentChatView::thoughtContentIsCollapsedAndToggles()
{
    AgentChatView view;
    view.resize(480, 400);
    view.show();
    QTest::qWait(30);

    view.appendThoughtChunk(QStringLiteral("step 1"));
    view.finishThought();
    QTest::qWait(20);

    auto* content = view.findChild<QLabel*>(QStringLiteral("ChatThought"));
    auto* header = view.findChild<QToolButton*>(QStringLiteral("ChatThoughtHeader"));
    QVERIFY(content != nullptr);
    QVERIFY(header != nullptr);
    QVERIFY(content->text().contains(QStringLiteral("step 1")));
    QVERIFY(!content->isVisible());

    header->click();
    QTest::qWait(20);
    QVERIFY(content->isVisible());

    header->click();
    QTest::qWait(20);
    QVERIFY(!content->isVisible());
}

void TestAgentChatView::replayedThoughtIsShownCollapsed()
{
    AgentChatView view;
    view.resize(480, 400);
    view.show();
    QTest::qWait(30);

    view.addUserMessage(QStringLiteral("question"));
    view.addThoughtMessage(QStringLiteral("replayed thought"));
    view.addAgentMessage(QStringLiteral("answer"));
    QTest::qWait(20);

    auto* content = view.findChild<QLabel*>(QStringLiteral("ChatThought"));
    auto* header = view.findChild<QToolButton*>(QStringLiteral("ChatThoughtHeader"));
    QVERIFY(content != nullptr);
    QVERIFY(header != nullptr);
    QVERIFY(content->text().contains(QStringLiteral("replayed thought")));
    QVERIFY(!content->isVisible());

    header->click();
    QTest::qWait(20);
    QVERIFY(content->isVisible());
}

void TestAgentChatView::runCommandCardShowsAndCopiesCommand()
{
    AgentChatView view;
    view.resize(480, 500);
    view.show();
    QTest::qWait(30);

    view.applyToolCallUpdate(QJsonObject{
        {QStringLiteral("sessionUpdate"), QStringLiteral("tool_call")},
        {QStringLiteral("toolCallId"), QStringLiteral("call-1")},
        {QStringLiteral("name"), QStringLiteral("shell")},
        {QStringLiteral("title"), QStringLiteral("shell")},
        {QStringLiteral("kind"), QStringLiteral("execute")},
        {QStringLiteral("status"), QStringLiteral("pending")},
        {QStringLiteral("rawInput"), QJsonObject{{QStringLiteral("cwd"), QStringLiteral("/tmp")}}},
    });
    view.applyToolCallUpdate(QJsonObject{
        {QStringLiteral("sessionUpdate"), QStringLiteral("tool_call_update")},
        {QStringLiteral("toolCallId"), QStringLiteral("call-1")},
        {QStringLiteral("status"), QStringLiteral("in_progress")},
        {QStringLiteral("kind"), QStringLiteral("execute")},
        {QStringLiteral("title"), QStringLiteral("echo hello")},
        {QStringLiteral("rawInput"), QJsonObject{{QStringLiteral("command"), QStringLiteral("echo hello")},
                                                 {QStringLiteral("cwd"), QStringLiteral("/tmp")}}},
    });

    QTest::qWait(30);
    const QList<QLabel*> labels = view.findChildren<QLabel*>(QStringLiteral("ChatTool"));
    QCOMPARE(labels.size(), 1);
    QVERIFY(labels.first()->text().contains(QStringLiteral("Run Command")));
    auto* content = view.findChild<QLabel*>(QStringLiteral("ChatToolContent"));
    auto* copy = view.findChild<QToolButton*>(QStringLiteral("ChatToolCopy"));
    QVERIFY(content != nullptr);
    QVERIFY(copy != nullptr);
    QVERIFY(content->isVisible());
    QVERIFY(content->text().contains(QStringLiteral("echo hello")));
    QVERIFY(copy->isVisible());

    copy->click();
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("echo hello"));
    QCOMPARE(copy->text(), QStringLiteral("Copied"));

    view.applyToolCallUpdate(QJsonObject{
        {QStringLiteral("sessionUpdate"), QStringLiteral("tool_call_update")},
        {QStringLiteral("toolCallId"), QStringLiteral("call-1")},
        {QStringLiteral("status"), QStringLiteral("completed")},
        {QStringLiteral("content"),
         QJsonArray{QJsonObject{
             {QStringLiteral("type"), QStringLiteral("content")},
             {QStringLiteral("content"), QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                                     {QStringLiteral("text"), QStringLiteral("hello\n")}}}}}},
    });
    QCOMPARE(view.findChildren<QLabel*>(QStringLiteral("ChatTool")).size(), 1);
    QVERIFY(!labels.first()->text().contains(QStringLiteral("in_progress")));
    QVERIFY(content->text().contains(QStringLiteral("echo hello")));
}

void TestAgentChatView::editToolCallIsCollapsedByDefault()
{
    AgentChatView view;
    view.resize(480, 500);
    view.show();
    QTest::qWait(30);

    view.applyToolCallUpdate(QJsonObject{
        {QStringLiteral("sessionUpdate"), QStringLiteral("tool_call")},
        {QStringLiteral("toolCallId"), QStringLiteral("call-2")},
        {QStringLiteral("name"), QStringLiteral("write")},
        {QStringLiteral("title"), QStringLiteral("write")},
        {QStringLiteral("kind"), QStringLiteral("edit")},
        {QStringLiteral("status"), QStringLiteral("pending")},
        {QStringLiteral("rawInput"), QJsonObject{}},
    });
    view.applyToolCallUpdate(QJsonObject{
        {QStringLiteral("sessionUpdate"), QStringLiteral("tool_call_update")},
        {QStringLiteral("toolCallId"), QStringLiteral("call-2")},
        {QStringLiteral("status"), QStringLiteral("in_progress")},
        {QStringLiteral("kind"), QStringLiteral("edit")},
        {QStringLiteral("title"), QStringLiteral("write")},
        {QStringLiteral("rawInput"), QJsonObject{{QStringLiteral("path"), QStringLiteral("note.txt")},
                                                 {QStringLiteral("content"), QStringLiteral("hi")}}},
        {QStringLiteral("locations"),
         QJsonArray{QJsonObject{{QStringLiteral("path"), QStringLiteral("/tmp/note.txt")}}}},
    });
    QTest::qWait(30);

    auto* label = view.findChild<QLabel*>(QStringLiteral("ChatTool"));
    auto* content = view.findChild<QLabel*>(QStringLiteral("ChatToolContent"));
    auto* toggle = view.findChild<QToolButton*>(QStringLiteral("ChatToolToggle"));
    QVERIFY(label != nullptr);
    QVERIFY(content != nullptr);
    QVERIFY(toggle != nullptr);
    QVERIFY(label->text().contains(QStringLiteral("Edit")));
    QVERIFY(label->text().contains(QStringLiteral("note.txt")));
    QVERIFY(!content->isVisible());
    QVERIFY(toggle->isVisible());

    toggle->click();
    QTest::qWait(20);
    QVERIFY(content->isVisible());
    QVERIFY(content->text().contains(QStringLiteral("hi")));

    // A completed update keeps the earlier input so the folded content stays useful.
    view.applyToolCallUpdate(QJsonObject{
        {QStringLiteral("sessionUpdate"), QStringLiteral("tool_call_update")},
        {QStringLiteral("toolCallId"), QStringLiteral("call-2")},
        {QStringLiteral("status"), QStringLiteral("completed")},
        {QStringLiteral("content"),
         QJsonArray{QJsonObject{
             {QStringLiteral("type"), QStringLiteral("content")},
             {QStringLiteral("content"), QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                                     {QStringLiteral("text"), QStringLiteral("Created file")}}}}}},
    });
    QVERIFY(content->isVisible());
    QVERIFY(content->text().contains(QStringLiteral("hi")));
}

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

void TestAgentChatView::longTokenWrapsInsteadOfWideningConversation()
{
    AgentChatView view;
    view.resize(480, 400);
    view.show();
    QTest::qWait(50);

    // A URL, hash or minified line has no break opportunity of its own. It must
    // not widen the conversation past the viewport, where the disabled
    // horizontal scrollbar would clip it.
    view.appendAgentChunk(QStringLiteral("see https://example.com/") + QString(300, QLatin1Char('x')));
    view.finishAgentMessage();
    QTest::qWait(100);

    QCOMPARE(view.widget()->width(), view.viewport()->width());

    auto* label = view.findChild<QLabel*>(QStringLiteral("ChatAgentText"));
    QVERIFY(label != nullptr);
    QVERIFY(label->width() <= view.viewport()->width());
    // Zero-width spaces let the label wrap instead of clipping the token.
    QVERIFY2(label->height() > label->fontMetrics().height(), qPrintable(QString::number(label->height())));
}

void TestAgentChatView::userMessageStaysVisibleAfterLongAgentToken()
{
    AgentChatView view;
    view.resize(480, 400);
    view.show();
    QTest::qWait(50);

    view.addUserMessage(QStringLiteral("what is this?"));
    view.appendAgentChunk(QStringLiteral("https://example.com/") + QString(300, QLatin1Char('x')));
    view.finishAgentMessage();
    QTest::qWait(100);

    // User bubbles are right-aligned. If an agent row widened the content, the
    // bubble would be pushed outside the visible area.
    auto* bubble = view.findChild<QFrame*>(QStringLiteral("ChatUserBubble"));
    QVERIFY(bubble != nullptr);
    const int right = bubble->mapTo(view.viewport(), QPoint(bubble->width(), 0)).x();
    QVERIFY2(right <= view.viewport()->width(), qPrintable(QString::number(right)));
}

QTEST_MAIN(TestAgentChatView)
#include "test_agent_chat_view.moc"
