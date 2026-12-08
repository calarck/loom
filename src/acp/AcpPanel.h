// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "acp/AgentTask.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTimer;
class QToolButton;

namespace loom {

class AcpClient;
class AgentTaskStore;
class GitService;

class AcpPanel : public QWidget
{
    Q_OBJECT

public:
    explicit AcpPanel(QWidget* parent = nullptr);
    ~AcpPanel() override;

    void setProjectRoot(const QString& root);
    void setUseWorktreeDefault(bool enabled);
    void setRestricted(bool restricted);
    void reloadAgents();
    void stop();

signals:
    void trustRequested();

private:
    struct AgentEntry
    {
        QString name;
        QString program;
        QStringList arguments;
    };

    void populateAgents();
    QString resolveExecutable(const QString& program) const;
    void startTask();
    void launchAgent(const QString& workingDirectory, bool allowRevert);
    void reviewChanges();
    void resumeTask();
    void sendMessage();
    void appendLine(const QString& text);
    void appendChunk(const QString& text);
    void handlePermission(const QJsonValue& requestId, const QJsonObject& toolCall, const QJsonArray& options);
    void reloadTasks(const QString& selectId = {});
    void showTask(const AgentTask& task);
    void saveTask();
    void recordMessage(const QString& role, const QString& text);
    void updateModelCombos();
    void deleteSelectedTask();

    AcpClient* m_client = nullptr;
    GitService* m_git = nullptr;
    std::unique_ptr<AgentTaskStore> m_taskStore;
    AgentTask m_currentTask;
    QVector<AgentTask> m_savedTasks;
    QComboBox* m_agents = nullptr;
    QComboBox* m_tasks = nullptr;
    QComboBox* m_models = nullptr;
    QComboBox* m_modes = nullptr;
    QCheckBox* m_useWorktree = nullptr;
    QPlainTextEdit* m_transcript = nullptr;
    QLineEdit* m_input = nullptr;
    QLabel* m_status = nullptr;
    QToolButton* m_newTaskButton = nullptr;
    QToolButton* m_reviewButton = nullptr;
    QToolButton* m_resumeButton = nullptr;
    QToolButton* m_deleteTaskButton = nullptr;
    QToolButton* m_sendButton = nullptr;
    QToolButton* m_stopButton = nullptr;
    QTimer* m_readyTimer = nullptr;
    QLabel* m_restrictedLabel = nullptr;
    QToolButton* m_trustButton = nullptr;
    QVector<AgentEntry> m_entries;
    QString m_projectRoot;
    QString m_worktreePath;
    QString m_activeTaskDirectory;
    QString m_agentTextBuffer;
    QString m_resumeSessionId;
    QStringList m_queue;
    bool m_allowRevert = false;
    bool m_turnRunning = false;
    bool m_showingHistory = false;
    bool m_restricted = false;
};

} // namespace loom
