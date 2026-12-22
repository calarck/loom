// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QJsonObject>
#include <QScrollArea>
#include <QString>
#include <QStringList>

class QFrame;
class QLabel;
class QTimer;
class QToolButton;
class QVBoxLayout;
class QWidget;

namespace loom {

/**
 * Conversation stream for the ACP panel.
 *
 * Rows follow the IDE convention: user prompts are right-aligned bubbles,
 * agent replies are plain text under a role header, and tool/thought/log
 * entries are compact muted rows instead of raw transcript lines.
 */
class AgentChatView : public QScrollArea
{
    Q_OBJECT

public:
    explicit AgentChatView(QWidget* parent = nullptr);

    void clear();
    void setEmptyText(const QString& text);
    void setProjectRoot(const QString& root);

    void addUserMessage(const QString& text);
    void addAgentMessage(const QString& text);
    void addThoughtMessage(const QString& text);
    void appendAgentChunk(const QString& text);
    void finishAgentMessage();

    void appendThoughtChunk(const QString& text);
    void finishThought();

    void addToolCall(const QString& id, const QString& title, const QString& detail = {});
    void applyToolCallUpdate(const QJsonObject& update);
    void addNotice(const QString& text);

signals:
    void newSessionRequested();
    /// Line and column are 1-based as written in the reference; 0 means unset.
    void fileLinkActivated(const QString& path, int line, int column);

private:
    struct ToolCallRow
    {
        QWidget* card = nullptr;
        QLabel* label = nullptr;
        QLabel* content = nullptr;
        QToolButton* toggle = nullptr;
        QToolButton* copy = nullptr;
        QString id;
        QString name;
        QString title;
        QString kind;
        QString status;
        QString legacyDetail;
        QString bodyText;
        QString copyText;
        QString outputText;
        QStringList locations;
        QJsonObject rawInput;
        bool structured = false;
        bool expanded = false;
        bool userToggled = false;
    };

    QLabel* createTextLabel(const QString& text, const QString& objectName, QWidget* parent);
    void openFileLink(const QString& href);
    QWidget* createAgentRow(QLabel** textLabel);
    void createEmptyState();
    void hideEmptyState();
    void removeRow(QWidget* row);
    void flushStreamingText();
    void scrollToBottom();
    void scrollToBottomIfFollowing();
    void pruneEmptyStreamingRows();
    void closeActiveStreams();
    void createThoughtRow();
    ToolCallRow& createToolCallRow(const QString& key);
    QString inferredToolKind(const ToolCallRow& row) const;
    QString toolCallHeader(const ToolCallRow& row) const;
    QString toolCallBody(const ToolCallRow& row) const;
    void refreshToolCallRow(ToolCallRow& row);

    QWidget* m_content = nullptr;
    QVBoxLayout* m_layout = nullptr;
    QWidget* m_emptyState = nullptr;
    QLabel* m_emptyHint = nullptr;

    QWidget* m_agentRow = nullptr;
    QLabel* m_agentText = nullptr;
    QString m_agentBuffer;
    bool m_agentPending = false;

    QWidget* m_thoughtRow = nullptr;
    QLabel* m_thoughtText = nullptr;
    QString m_thoughtBuffer;
    bool m_thoughtPending = false;

    QTimer* m_flushTimer = nullptr;

    QHash<QString, ToolCallRow> m_toolCalls;
    int m_anonymousCallSeq = 0;

    QString m_projectRoot;
    QString m_emptyText;
    bool m_followOutput = true;
};

} // namespace loom
