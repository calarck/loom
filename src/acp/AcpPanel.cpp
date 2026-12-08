// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AcpPanel.h"

#include "workbench/components/Ui.h"

#include "acp/AcpClient.h"
#include "acp/AgentTaskStore.h"
#include "settings/Settings.h"
#include "vcs/DiffReviewDialog.h"
#include "vcs/GitService.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

namespace loom {

AcpPanel::AcpPanel(QWidget* parent) : QWidget(parent), m_git(new GitService(this))
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    auto* topRow = new QHBoxLayout;
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(4);

    m_agents = new QComboBox(this);
    topRow->addWidget(m_agents, 1);

    m_newTaskButton = new QToolButton(this);
    m_newTaskButton->setText(tr("New Task"));
    topRow->addWidget(m_newTaskButton);

    m_stopButton = new QToolButton(this);
    m_stopButton->setText(tr("Stop"));
    m_stopButton->setObjectName(QStringLiteral("acpStopButton"));
    topRow->addWidget(m_stopButton);

    m_newTaskButton->setObjectName(QStringLiteral("acpNewTaskButton"));

    root->addLayout(topRow);

    auto* secondRow = new QHBoxLayout;
    secondRow->setContentsMargins(0, 0, 0, 0);
    secondRow->setSpacing(4);

    m_useWorktree = new QCheckBox(tr("Worktree"), this);
    m_useWorktree->setChecked(SettingsService::instance().settings().agentUseWorktree);
    m_useWorktree->setToolTip(tr("Run the agent in an isolated git worktree"));
    secondRow->addWidget(m_useWorktree);

    m_reviewButton = new QToolButton(this);
    m_reviewButton->setText(tr("Review Changes"));
    m_reviewButton->setEnabled(false);
    secondRow->addWidget(m_reviewButton);

    m_resumeButton = new QToolButton(this);
    m_resumeButton->setText(tr("Resume"));
    m_resumeButton->setEnabled(false);
    secondRow->addWidget(m_resumeButton);

    m_deleteTaskButton = new QToolButton(this);
    m_deleteTaskButton->setText(tr("Delete"));
    secondRow->addWidget(m_deleteTaskButton);
    secondRow->addStretch(1);

    root->addLayout(secondRow);

    auto* restrictedRow = new QHBoxLayout;
    restrictedRow->setContentsMargins(0, 0, 0, 0);
    restrictedRow->setSpacing(4);

    m_restrictedLabel = new QLabel(tr("Project is restricted. Trust it to use AI agents."), this);
    m_restrictedLabel->setObjectName(QStringLiteral("PanelHint"));
    m_restrictedLabel->setWordWrap(true);
    restrictedRow->addWidget(m_restrictedLabel, 1);

    m_trustButton = new QToolButton(this);
    m_trustButton->setObjectName(QStringLiteral("acpTrustButton"));
    m_trustButton->setText(tr("Trust Project"));
    connect(m_trustButton, &QToolButton::clicked, this, &AcpPanel::trustRequested);
    restrictedRow->addWidget(m_trustButton);

    m_restrictedLabel->hide();
    m_trustButton->hide();
    root->addLayout(restrictedRow);

    m_tasks = new QComboBox(this);
    root->addWidget(m_tasks);

    auto* modelRow = new QHBoxLayout;
    modelRow->setContentsMargins(0, 0, 0, 0);
    modelRow->setSpacing(4);

    m_models = new QComboBox(this);
    m_models->setEnabled(false);
    modelRow->addWidget(m_models, 1);

    m_modes = new QComboBox(this);
    m_modes->setEnabled(false);
    modelRow->addWidget(m_modes, 1);

    root->addLayout(modelRow);

    m_status = new QLabel(tr("ACP: idle"), this);
    m_status->setObjectName(QStringLiteral("PanelHint"));
    root->addWidget(m_status);

    m_transcript = new QPlainTextEdit(this);
    m_transcript->setReadOnly(true);
    m_transcript->setPlaceholderText(tr("Agent conversation will appear here."));
    root->addWidget(m_transcript, 1);

    auto* inputRow = new QHBoxLayout;
    inputRow->setContentsMargins(0, 0, 0, 0);
    inputRow->setSpacing(4);

    m_input = ui::lineEdit(tr("Ask the agent..."), this);
    m_input->setObjectName(QStringLiteral("acpInput"));
    m_input->setEnabled(false);
    inputRow->addWidget(m_input, 1);

    m_sendButton = new QToolButton(this);
    m_sendButton->setObjectName(QStringLiteral("acpSendButton"));
    m_sendButton->setText(tr("Send"));
    m_sendButton->setEnabled(false);
    inputRow->addWidget(m_sendButton);

    root->addLayout(inputRow);

    m_readyTimer = new QTimer(this);
    m_readyTimer->setSingleShot(true);
    m_readyTimer->setInterval(15000);
    connect(m_readyTimer, &QTimer::timeout, this, [this] {
        if (m_client && !m_client->isReady()) {
            appendLine(tr("Agent did not become ready. Check that it is installed and signed in."));
            m_status->setText(tr("ACP: no response"));
        }
    });

    populateAgents();

    connect(m_newTaskButton, &QToolButton::clicked, this, &AcpPanel::startTask);
    connect(m_reviewButton, &QToolButton::clicked, this, &AcpPanel::reviewChanges);
    connect(m_resumeButton, &QToolButton::clicked, this, &AcpPanel::resumeTask);
    connect(m_deleteTaskButton, &QToolButton::clicked, this, &AcpPanel::deleteSelectedTask);
    connect(m_stopButton, &QToolButton::clicked, this, &AcpPanel::stop);
    connect(m_sendButton, &QToolButton::clicked, this, &AcpPanel::sendMessage);
    connect(m_input, &QLineEdit::returnPressed, this, &AcpPanel::sendMessage);

    connect(m_tasks, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index <= 0) {
            return;
        }

        const QString id = m_tasks->itemData(index).toString();
        for (const AgentTask& task : m_savedTasks) {
            if (task.id != id) {
                continue;
            }
            if (m_currentTask.id == id) {
                return;
            }
            if (m_turnRunning || (m_client && m_client->isReady())) {
                if (QMessageBox::question(this, tr("Switch Task"), tr("Stop the running agent and open this task?"),
                                          QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
                    reloadTasks(m_currentTask.id);
                    return;
                }
                stop();
            }
            showTask(task);
            return;
        }
    });

    connect(m_models, &QComboBox::currentIndexChanged, this, [this](int) {
        if (!m_client || m_showingHistory) {
            return;
        }
        const QString id = m_models->currentData().toString();
        m_client->setModel(id);
        m_currentTask.modelId = id;
        saveTask();
    });
    connect(m_modes, &QComboBox::currentIndexChanged, this, [this](int) {
        if (!m_client || m_showingHistory) {
            return;
        }
        const QString id = m_modes->currentData().toString();
        m_client->setMode(id);
        m_currentTask.modeId = id;
        saveTask();
    });
}

AcpPanel::~AcpPanel()
{
    if (m_client) {
        m_client->stop();
    }
}

void AcpPanel::setProjectRoot(const QString& root)
{
    m_projectRoot = root;
    m_taskStore = std::make_unique<AgentTaskStore>(root + QStringLiteral("/.loom/agent/tasks"));
    reloadTasks();
}

void AcpPanel::setUseWorktreeDefault(bool enabled)
{
    if (m_useWorktree) {
        m_useWorktree->setChecked(enabled);
    }
}

void AcpPanel::setRestricted(bool restricted)
{
    m_restricted = restricted;

    if (m_restrictedLabel) {
        m_restrictedLabel->setVisible(restricted);
    }
    if (m_trustButton) {
        m_trustButton->setVisible(restricted);
    }
    if (m_newTaskButton) {
        m_newTaskButton->setEnabled(!restricted);
    }
    if (m_agents) {
        m_agents->setEnabled(!restricted);
    }

    if (restricted) {
        m_input->setEnabled(false);
        m_sendButton->setEnabled(false);
        m_resumeButton->setEnabled(false);
        m_models->setEnabled(false);
        m_modes->setEnabled(false);
        m_status->setText(tr("ACP: restricted"));
    }
}

void AcpPanel::reloadAgents()
{
    const QString current = m_agents->currentText();
    populateAgents();
    const int index = m_agents->findText(current);
    if (index >= 0) {
        m_agents->setCurrentIndex(index);
    }
}

void AcpPanel::stop()
{
    if (m_client) {
        m_client->stop();
    }

    m_turnRunning = false;
    m_queue.clear();
    m_input->setEnabled(false);
    m_sendButton->setEnabled(false);
    m_status->setText(tr("ACP: stopped"));

    if (!m_currentTask.id.isEmpty()) {
        m_currentTask.status = QStringLiteral("stopped");
        saveTask();
    }
}

void AcpPanel::populateAgents()
{
    m_entries = {
        {QStringLiteral("OpenCode"), QStringLiteral("opencode"), {QStringLiteral("acp")}},
        {QStringLiteral("Gemini CLI"), QStringLiteral("gemini"), {QStringLiteral("--experimental-acp")}},
        {QStringLiteral("GitHub Copilot"), QStringLiteral("copilot"), {QStringLiteral("--acp")}},
        {QStringLiteral("Cursor"), QStringLiteral("cursor-agent"), {QStringLiteral("acp")}},
        {QStringLiteral("Qwen Code"), QStringLiteral("qwen"), {QStringLiteral("--experimental-acp")}},
        {QStringLiteral("Goose"), QStringLiteral("goose"), {QStringLiteral("acp")}},
        {QStringLiteral("Kimi CLI"), QStringLiteral("kimi"), {QStringLiteral("acp")}},
    };

    QString custom = SettingsService::instance().settings().customAgentCommand;
    if (custom.isEmpty()) {
        custom = qEnvironmentVariable("LOOM_ACP_AGENT");
    }
    if (!custom.isEmpty()) {
        const QStringList parts = QProcess::splitCommand(custom);
        if (!parts.isEmpty()) {
            m_entries.append(AgentEntry{QStringLiteral("Custom"), parts.first(), parts.mid(1)});
        }
    }

    m_agents->clear();
    for (const AgentEntry& entry : m_entries) {
        m_agents->addItem(entry.name);
    }
}

QString AcpPanel::resolveExecutable(const QString& program) const
{
    if (program.isEmpty()) {
        return {};
    }

    const QFileInfo direct(program);
    if (direct.isFile() && direct.isExecutable()) {
        return direct.absoluteFilePath();
    }

    const QString fromPath = QStandardPaths::findExecutable(program);
    if (!fromPath.isEmpty()) {
        return fromPath;
    }

    const QString home = QDir::homePath();
    const QStringList directories{
        home + QStringLiteral("/.local/bin"),
        home + QStringLiteral("/.volta/bin"),
        home + QStringLiteral("/.fnm/aliases/default/bin"),
        home + QStringLiteral("/.npm-global/bin"),
        home + QStringLiteral("/.bun/bin"),
        QStringLiteral("/usr/local/bin"),
        QStringLiteral("/opt/homebrew/bin"),
        QStringLiteral("/usr/bin"),
    };
    for (const QString& directory : directories) {
        const QString candidate = directory + QLatin1Char('/') + program;
        if (QFileInfo(candidate).isExecutable()) {
            return candidate;
        }
    }

    const QDir nvm(home + QStringLiteral("/.nvm/versions/node"));
    const QFileInfoList versions = nvm.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
    for (const QFileInfo& version : versions) {
        const QString candidate = version.absoluteFilePath() + QStringLiteral("/bin/") + program;
        if (QFileInfo(candidate).isExecutable()) {
            return candidate;
        }
    }

#ifdef Q_OS_WIN
    const QString appData = qEnvironmentVariable("APPDATA");
    if (!appData.isEmpty()) {
        for (const QString& suffix : {QString(), QStringLiteral(".cmd"), QStringLiteral(".exe")}) {
            const QString candidate = appData + QStringLiteral("/npm/") + program + suffix;
            if (QFileInfo(candidate).isExecutable()) {
                return candidate;
            }
        }
    }
#endif

    return {};
}

void AcpPanel::startTask()
{
    if (m_restricted) {
        return;
    }

    if (m_client) {
        m_client->stop();
        m_client->deleteLater();
        m_client = nullptr;
    }

    m_turnRunning = false;
    m_queue.clear();
    m_agentTextBuffer.clear();
    m_resumeSessionId.clear();
    m_showingHistory = false;
    m_transcript->clear();
    m_input->setEnabled(false);
    m_sendButton->setEnabled(false);
    m_models->clear();
    m_modes->clear();
    m_models->setEnabled(false);
    m_modes->setEnabled(false);

    m_currentTask = AgentTask{};
    m_currentTask.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_currentTask.name = tr("Task %1").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")));
    m_currentTask.agentName = m_agents->currentText();
    m_currentTask.workingDirectory = m_projectRoot;
    m_currentTask.status = QStringLiteral("running");
    m_currentTask.createdAt = QDateTime::currentDateTimeUtc();
    m_currentTask.updatedAt = m_currentTask.createdAt;
    saveTask();
    reloadTasks(m_currentTask.id);

    m_reviewButton->setEnabled(false);
    m_resumeButton->setEnabled(false);
    m_worktreePath.clear();

    const bool useWorktree =
        m_useWorktree && m_useWorktree->isChecked() && QFileInfo::exists(m_projectRoot + QStringLiteral("/.git"));
    if (!useWorktree) {
        launchAgent(m_projectRoot, false);
        return;
    }

    const QString slug = QStringLiteral("task-") + QDateTime::currentDateTime().toString(QStringLiteral("MMdd-HHmmss"));
    const QString parent = m_projectRoot + QStringLiteral(".worktrees");
    QDir().mkpath(parent);
    const QString path = parent + QLatin1Char('/') + slug;
    const QString branch = QStringLiteral("agent/") + slug;

    m_newTaskButton->setEnabled(false);
    m_status->setText(tr("ACP: creating worktree..."));
    m_git->setRepositoryRoot(m_projectRoot);
    m_git->runCommand({QStringLiteral("worktree"), QStringLiteral("add"), QStringLiteral("-b"), branch, path},
                      [this, path, branch](int code, const QByteArray& output, const QByteArray& error) {
                          m_newTaskButton->setEnabled(true);
                          if (code != 0) {
                              appendLine(
                                  tr("Worktree failed: %1").arg(QString::fromUtf8(error.isEmpty() ? output : error)));
                              launchAgent(m_projectRoot, false);
                              return;
                          }
                          m_worktreePath = path;
                          appendLine(tr("Worktree: %1 (%2)").arg(path, branch));
                          launchAgent(path, true);
                      });
}

void AcpPanel::launchAgent(const QString& workingDirectory, bool allowRevert)
{
    m_activeTaskDirectory = workingDirectory;
    m_allowRevert = allowRevert;
    m_currentTask.workingDirectory = workingDirectory;
    saveTask();

    const int index = m_agents->currentIndex();
    if (index < 0 || index >= m_entries.size()) {
        return;
    }

    const AgentEntry entry = m_entries.at(index);
    const QString executable = resolveExecutable(entry.program);
    if (executable.isEmpty()) {
        appendLine(
            tr("Agent executable not found: %1\nSet an absolute command in Settings > Agents.").arg(entry.program));
        m_status->setText(tr("ACP: agent not found"));
        return;
    }

    appendLine(tr("Starting %1...").arg(entry.name));

    const bool resuming = !m_resumeSessionId.isEmpty();
    m_client = new AcpClient(this);
    m_client->setResumeSessionId(m_resumeSessionId);
    connect(m_client, &AcpClient::ready, this, [this, resuming](const QString& sessionId) {
        m_status->setText(tr("ACP: ready"));
        if (m_readyTimer) {
            m_readyTimer->stop();
        }
        m_input->setEnabled(true);
        m_sendButton->setEnabled(true);
        appendLine(resuming ? tr("[resumed session %1]").arg(sessionId) : tr("[session %1]").arg(sessionId));
        m_resumeSessionId.clear();

        m_currentTask.sessionId = sessionId;
        m_currentTask.status = QStringLiteral("ready");
        saveTask();
        updateModelCombos();
        reloadTasks(m_currentTask.id);
    });
    connect(m_client, &AcpClient::messageChunk, this, [this](const QString& text) {
        m_agentTextBuffer.append(text);
        appendChunk(text);
    });
    connect(m_client, &AcpClient::thoughtChunk, this,
            [this](const QString& text) { appendChunk(QStringLiteral("\n[thinking] ") + text); });
    connect(m_client, &AcpClient::toolCallStarted, this,
            [this](const QString& title, const QString& kind, const QString& status) {
                appendLine(QStringLiteral("\n[tool] %1 (%2, %3)").arg(title, kind, status));
            });
    connect(m_client, &AcpClient::toolCallUpdated, this, [this](const QString& title, const QString& status) {
        appendLine(QStringLiteral("[tool] %1: %2").arg(title, status));
    });
    connect(m_client, &AcpClient::subagentUpdate, this, [this](const QJsonObject& update) {
        const QString kind = update.value(QStringLiteral("sessionUpdate")).toString();
        const QString id =
            update.value(QStringLiteral("subagentId")).toString(update.value(QStringLiteral("id")).toString());
        if (kind.endsWith(QStringLiteral("message_chunk"))) {
            const QJsonObject content = update.value(QStringLiteral("content")).toObject();
            appendChunk(QStringLiteral("\n[subagent %1] ").arg(id) + content.value(QStringLiteral("text")).toString());
        } else {
            appendLine(QStringLiteral("[subagent %1] %2").arg(id, kind));
        }
    });
    connect(m_client, &AcpClient::permissionRequested, this, &AcpPanel::handlePermission);
    connect(m_client, &AcpClient::promptFinished, this, [this](const QString& reason) {
        appendLine(tr("\n[turn finished: %1]").arg(reason));
        if (!m_agentTextBuffer.isEmpty()) {
            recordMessage(QStringLiteral("agent"), m_agentTextBuffer);
            m_agentTextBuffer.clear();
        }

        m_turnRunning = false;
        m_currentTask.status = QStringLiteral("ready");
        saveTask();
        m_reviewButton->setEnabled(true);

        if (!m_queue.isEmpty() && m_client) {
            const QString next = m_queue.takeFirst();
            appendLine(tr("[sending queued message]"));
            m_turnRunning = true;
            m_client->sendPrompt(next);
        } else {
            reloadTasks(m_currentTask.id);
        }
    });
    connect(m_client, &AcpClient::stateChanged, this, [this](const QString& state) {
        m_status->setText(tr("ACP: %1").arg(state));
        if (state == QStringLiteral("error") || state == QStringLiteral("stopped")) {
            if (m_readyTimer) {
                m_readyTimer->stop();
            }
            m_currentTask.status = state;
            saveTask();
        }
    });
    connect(m_client, &AcpClient::modelsChanged, this, &AcpPanel::updateModelCombos);
    connect(m_client, &AcpClient::modesChanged, this, &AcpPanel::updateModelCombos);
    connect(m_client, &AcpClient::logMessage, this,
            [this](const QString& message) { appendLine(QStringLiteral("[log] ") + message); });
    connect(m_client, &AcpClient::fileRead, this,
            [this](const QString& path) { appendLine(QStringLiteral("[fs] read %1").arg(path)); });
    connect(m_client, &AcpClient::fileWritten, this,
            [this](const QString& path) { appendLine(QStringLiteral("[fs] write %1").arg(path)); });

    AcpAgentConfig config;
    config.id = entry.name;
    config.name = entry.name;
    config.program = executable;
    config.arguments = entry.arguments;
    config.workingDirectory = workingDirectory;

    QString error;
    if (!m_client->start(config, &error)) {
        appendLine(tr("Failed to start: %1").arg(error));
    } else if (m_readyTimer) {
        m_readyTimer->start();
    }
}

void AcpPanel::reviewChanges()
{
    if (m_activeTaskDirectory.isEmpty()) {
        return;
    }

    DiffReviewDialog dialog(m_activeTaskDirectory, m_allowRevert, this);
    dialog.exec();
}

void AcpPanel::sendMessage()
{
    const QString text = m_input->text().trimmed();
    if (text.isEmpty() || !m_client || m_showingHistory) {
        return;
    }

    m_input->clear();

    if (m_turnRunning) {
        m_queue.append(text);
        appendLine(tr("[queued] %1").arg(text));
        return;
    }

    m_turnRunning = true;
    appendLine(QStringLiteral("You: ") + text);
    recordMessage(QStringLiteral("user"), text);
    appendChunk(QStringLiteral("\nAgent: "));
    m_client->sendPrompt(text);
}

void AcpPanel::appendLine(const QString& text) { m_transcript->appendPlainText(text); }

void AcpPanel::appendChunk(const QString& text)
{
    QTextCursor cursor(m_transcript->document());
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(text);
    m_transcript->setTextCursor(cursor);
    m_transcript->ensureCursorVisible();
}

void AcpPanel::handlePermission(const QJsonValue& requestId, const QJsonObject& toolCall, const QJsonArray& options)
{
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(tr("Agent Permission"));
    box.setText(tr("The agent wants to: %1").arg(toolCall.value(QStringLiteral("title")).toString()));
    box.setInformativeText(toolCall.value(QStringLiteral("kind")).toString());

    QVector<QString> optionIds;
    QVector<QAbstractButton*> buttons;
    for (const QJsonValue& value : options) {
        const QJsonObject option = value.toObject();
        const QString optionId = option.value(QStringLiteral("optionId")).toString();
        const QString name = option.value(QStringLiteral("name")).toString(optionId);
        optionIds.append(optionId);
        buttons.append(box.addButton(name, QMessageBox::ActionRole));
    }

    box.exec();

    const int index = buttons.indexOf(box.clickedButton());
    if (index >= 0 && m_client) {
        m_client->respondPermission(requestId, optionIds.at(index));
    }
}

void AcpPanel::reloadTasks(const QString& selectId)
{
    m_savedTasks = m_taskStore ? m_taskStore->loadAll() : QVector<AgentTask>{};

    const QSignalBlocker blocker(m_tasks);
    m_tasks->clear();
    m_tasks->addItem(tr("New task"), QString());
    for (const AgentTask& task : m_savedTasks) {
        m_tasks->addItem(QStringLiteral("%1 [%2]").arg(task.name, task.status), task.id);
    }

    const QString target = selectId.isEmpty() ? m_currentTask.id : selectId;
    const int index = target.isEmpty() ? 0 : m_tasks->findData(target);
    m_tasks->setCurrentIndex(qMax(0, index));
}

void AcpPanel::showTask(const AgentTask& task)
{
    m_currentTask = task;
    m_showingHistory = true;

    m_transcript->clear();
    for (const AgentTaskMessage& message : task.messages) {
        m_transcript->appendPlainText((message.role == QStringLiteral("user") ? tr("You: ") : tr("Agent: ")) +
                                      message.text);
    }

    bool agentAvailable = false;
    for (const AgentEntry& entry : m_entries) {
        if (entry.name == task.agentName) {
            agentAvailable = true;
        }
    }

    m_resumeButton->setEnabled(!task.sessionId.isEmpty() && agentAvailable);
    m_input->setEnabled(false);
    m_sendButton->setEnabled(false);
    m_models->setEnabled(false);
    m_modes->setEnabled(false);
    m_status->setText(tr("ACP: history (%1)").arg(task.status));
}

void AcpPanel::resumeTask()
{
    if (m_currentTask.sessionId.isEmpty()) {
        return;
    }

    int index = -1;
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).name == m_currentTask.agentName) {
            index = i;
        }
    }
    if (index < 0) {
        appendLine(tr("Agent is not available: %1").arg(m_currentTask.agentName));
        return;
    }

    if (m_client) {
        m_client->stop();
        m_client->deleteLater();
        m_client = nullptr;
    }

    m_agents->setCurrentIndex(index);
    m_resumeSessionId = m_currentTask.sessionId;
    m_showingHistory = false;
    m_turnRunning = false;
    m_queue.clear();

    const QString directory =
        QFileInfo(m_currentTask.workingDirectory).isDir() ? m_currentTask.workingDirectory : m_projectRoot;
    launchAgent(directory, m_allowRevert);
}

void AcpPanel::saveTask()
{
    if (!m_taskStore || m_currentTask.id.isEmpty()) {
        return;
    }

    m_currentTask.updatedAt = QDateTime::currentDateTimeUtc();
    m_taskStore->save(m_currentTask);
}

void AcpPanel::recordMessage(const QString& role, const QString& text)
{
    if (text.isEmpty()) {
        return;
    }

    m_currentTask.messages.append(AgentTaskMessage{role, text, QDateTime::currentDateTimeUtc()});
    saveTask();
}

void AcpPanel::updateModelCombos()
{
    if (!m_client) {
        return;
    }

    const QSignalBlocker modelBlocker(m_models);
    const QSignalBlocker modeBlocker(m_modes);

    m_models->clear();
    for (const QJsonValue& value : m_client->availableModels()) {
        const QJsonObject object = value.toObject();
        const QString id = object.value(QStringLiteral("modelId")).toString();
        m_models->addItem(object.value(QStringLiteral("name")).toString(id), id);
    }
    m_models->setCurrentIndex(m_models->findData(m_client->currentModelId()));
    m_models->setEnabled(m_models->count() > 0);

    m_modes->clear();
    for (const QJsonValue& value : m_client->availableModes()) {
        const QJsonObject object = value.toObject();
        const QString id = object.value(QStringLiteral("modeId")).toString();
        m_modes->addItem(object.value(QStringLiteral("name")).toString(id), id);
    }
    m_modes->setCurrentIndex(m_modes->findData(m_client->currentModeId()));
    m_modes->setEnabled(m_modes->count() > 0);
}

void AcpPanel::deleteSelectedTask()
{
    const QString id = m_tasks->currentData().toString();
    if (id.isEmpty()) {
        return;
    }

    if (m_turnRunning && m_currentTask.id == id) {
        appendLine(tr("Stop the agent before deleting its task"));
        return;
    }

    if (QMessageBox::question(this, tr("Delete Task"), tr("Delete this task and its history?"),
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    if (m_taskStore) {
        m_taskStore->remove(id);
    }
    if (m_currentTask.id == id) {
        m_currentTask = AgentTask{};
        m_transcript->clear();
    }
    reloadTasks();
}

} // namespace loom
