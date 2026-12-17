// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AcpPanel.h"

#include "workbench/IconRegistry.h"
#include "workbench/components/Ui.h"

#include "acp/AcpClient.h"
#include "acp/AgentChatView.h"
#include "acp/AgentTaskStore.h"
#include "settings/Settings.h"
#include "vcs/DiffReviewDialog.h"
#include "vcs/GitService.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMimeDatabase>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <algorithm>

namespace loom {

AcpPanel::AcpPanel(QWidget* parent) : QWidget(parent), m_git(new GitService(this))
{
    setAcceptDrops(true);
    m_useWorktreeEnabled = SettingsService::instance().settings().agentUseWorktree;

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(6);

    const auto iconButton = [this](const QString& iconName, const QString& tooltip, const QString& objectName) {
        auto* button = new QToolButton(this);
        button->setObjectName(objectName);
        button->setIcon(IconRegistry::instance().icon(iconName));
        button->setIconSize(QSize(16, 16));
        button->setToolTip(tooltip);
        button->setAccessibleName(tooltip);
        button->setAutoRaise(true);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setFixedSize(24, 24);
        return button;
    };

    auto* headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->setSpacing(4);

    m_agents = ui::comboBox({}, this);
    m_agents->setProperty("loomCompact", true);
    m_agents->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_agents->setMinimumContentsLength(8);
    m_agents->setMaximumWidth(140);
    headerRow->addWidget(m_agents);

    m_worktreeLabel = new QLabel(this);
    m_worktreeLabel->setObjectName(QStringLiteral("ChatStatus"));
    m_worktreeLabel->setMaximumWidth(110);
    m_worktreeLabel->hide();
    headerRow->addWidget(m_worktreeLabel);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("ChatStatus"));
    m_status->hide();
    headerRow->addWidget(m_status, 1);

    m_newTaskButton = new QToolButton(this);
    m_newTaskButton->setObjectName(QStringLiteral("acpNewTaskButton"));
    m_newTaskButton->setText(tr("New Task"));
    m_newTaskButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_newTaskButton->setAutoRaise(true);
    headerRow->addWidget(m_newTaskButton);

    m_overflowButton = iconButton(QStringLiteral("more"), tr("More"), QStringLiteral("acpMoreButton"));
    headerRow->addWidget(m_overflowButton);

    m_overflowMenu = new QMenu(m_overflowButton);
    connect(m_overflowButton, &QToolButton::clicked, this,
            [this] { m_overflowMenu->exec(m_overflowButton->mapToGlobal(QPoint(0, m_overflowButton->height()))); });
    connect(m_overflowMenu, &QMenu::aboutToShow, this, &AcpPanel::rebuildOverflowMenu);

    root->addLayout(headerRow);

    m_taskRow = new QWidget(this);
    auto* taskRow = new QHBoxLayout(m_taskRow);
    taskRow->setContentsMargins(0, 0, 0, 0);
    taskRow->setSpacing(4);

    m_tasks = ui::comboBox({}, m_taskRow);
    m_tasks->setProperty("loomCompact", true);
    m_tasks->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_tasks->setMinimumContentsLength(12);
    taskRow->addWidget(m_tasks, 1);

    m_reviewButton = iconButton(QStringLiteral("git"), tr("Review Changes"), {});
    m_reviewButton->setEnabled(false);
    taskRow->addWidget(m_reviewButton);

    m_resumeButton = iconButton(QStringLiteral("run"), tr("Resume"), {});
    m_resumeButton->setEnabled(false);
    taskRow->addWidget(m_resumeButton);

    m_deleteTaskButton = iconButton(QStringLiteral("close"), tr("Delete Task"), {});
    taskRow->addWidget(m_deleteTaskButton);

    m_taskRow->hide();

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

    m_chat = new AgentChatView(this);
    m_chat->setEmptyText(tr("Start a task or pick one from history to see the conversation."));

    auto* composer = new QFrame(this);
    composer->setObjectName(QStringLiteral("ChatComposer"));
    auto* composerLayout = new QVBoxLayout(composer);
    composerLayout->setContentsMargins(6, 4, 6, 4);
    composerLayout->setSpacing(4);

    m_contextBar = new QWidget(composer);
    m_contextBar->setObjectName(QStringLiteral("acpContextBar"));
    m_contextLayout = new QHBoxLayout(m_contextBar);
    m_contextLayout->setContentsMargins(0, 0, 0, 0);
    m_contextLayout->setSpacing(4);
    composerLayout->addWidget(m_contextBar);
    rebuildContextChips();

    m_input = new QPlainTextEdit(composer);
    m_input->setObjectName(QStringLiteral("acpInput"));
    m_input->setPlaceholderText(tr("Ask the agent... (Enter to send, Shift+Enter for a new line)"));
    m_input->setFrameShape(QFrame::NoFrame);
    m_input->document()->setDocumentMargin(0);
    m_input->setMinimumHeight(32);
    m_input->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_input->setEnabled(false);
    m_input->setAcceptDrops(false);
    m_input->viewport()->setAcceptDrops(false);
    m_input->installEventFilter(this);
    composerLayout->addWidget(m_input);

    auto* composerBar = new QHBoxLayout;
    composerBar->setContentsMargins(0, 0, 0, 0);
    composerBar->setSpacing(4);

    m_modelButton = new QToolButton(composer);
    m_modelButton->setObjectName(QStringLiteral("acpModelButton"));
    m_modelButton->setPopupMode(QToolButton::InstantPopup);
    m_modelButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_modelButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_modelButton->setMinimumWidth(150);
    m_modelButton->setEnabled(false);
    m_modelButton->setToolTip(tr("Select model"));
    m_modelMenu = new QMenu(m_modelButton);
    m_modelButton->setMenu(m_modelMenu);
    composerBar->addWidget(m_modelButton, 1);

    m_modelSearch = ui::lineEdit({}, m_modelMenu);
    m_modelSearch->setPlaceholderText(tr("Search models..."));
    m_modelSearch->setClearButtonEnabled(true);
    m_modelSearch->setMinimumWidth(320);
    m_modelSearch->addAction(IconRegistry::instance().icon(QStringLiteral("search")), QLineEdit::LeadingPosition);
    auto* searchAction = new QWidgetAction(m_modelMenu);
    searchAction->setDefaultWidget(m_modelSearch);
    m_modelMenu->addAction(searchAction);

    m_modelList = new QListWidget(m_modelMenu);
    m_modelList->setUniformItemSizes(true);
    m_modelList->setMinimumWidth(320);
    m_modelList->setMaximumHeight(320);
    auto* listAction = new QWidgetAction(m_modelMenu);
    listAction->setDefaultWidget(m_modelList);
    m_modelMenu->addAction(listAction);

    m_thoughtLevels = ui::comboBox({}, composer);
    m_thoughtLevels->setObjectName(QStringLiteral("acpThoughtLevels"));
    m_thoughtLevels->setProperty("loomCompact", true);
    m_thoughtLevels->setEnabled(false);
    m_thoughtLevels->setMinimumContentsLength(5);
    m_thoughtLevels->setMaximumWidth(84);
    m_thoughtLevels->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_thoughtLevels->setToolTip(tr("Reasoning effort"));
    composerBar->addWidget(m_thoughtLevels);

    m_modes = ui::comboBox({}, composer);
    m_modes->setObjectName(QStringLiteral("acpModes"));
    m_modes->setProperty("loomCompact", true);
    m_modes->setEnabled(false);
    m_modes->setMinimumContentsLength(5);
    m_modes->setMaximumWidth(68);
    m_modes->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_modes->setToolTip(tr("Agent mode"));
    composerBar->addWidget(m_modes);

    m_sendButton = iconButton(QStringLiteral("run"), tr("Send"), QStringLiteral("acpSendButton"));
    m_sendButton->setParent(composer);
    m_sendButton->setEnabled(false);
    composerBar->addWidget(m_sendButton);

    composerLayout->addLayout(composerBar);
    m_composer = composer;

    // A splitter between the conversation and the composer lets the user drag
    // the input box taller or shorter instead of being stuck at one height.
    auto* chatSplitter = new QSplitter(Qt::Vertical, this);
    chatSplitter->setObjectName(QStringLiteral("acpChatSplitter"));
    chatSplitter->setHandleWidth(4);
    chatSplitter->setChildrenCollapsible(false);
    chatSplitter->addWidget(m_chat);
    chatSplitter->addWidget(m_composer);
    chatSplitter->setStretchFactor(0, 1);
    chatSplitter->setStretchFactor(1, 0);
    root->addWidget(chatSplitter, 1);
    m_composer->hide();

    m_readyTimer = new QTimer(this);
    m_readyTimer->setSingleShot(true);
    m_readyTimer->setInterval(15000);
    connect(m_readyTimer, &QTimer::timeout, this, [this] {
        if (m_client && !m_client->isReady()) {
            appendLine(tr("Agent did not become ready. Check that it is installed and signed in."));
            setStatus(tr("ACP: no response"));
        }
    });

    populateAgents();

    connect(m_newTaskButton, &QToolButton::clicked, this, &AcpPanel::startTask);
    connect(m_chat, &AgentChatView::newSessionRequested, this, &AcpPanel::startTask);
    connect(m_chat, &AgentChatView::fileLinkActivated, this, &AcpPanel::openFileRequested);
    connect(m_reviewButton, &QToolButton::clicked, this, &AcpPanel::reviewChanges);
    connect(m_resumeButton, &QToolButton::clicked, this, &AcpPanel::resumeTask);
    connect(m_deleteTaskButton, &QToolButton::clicked, this, &AcpPanel::deleteSelectedTask);
    connect(m_sendButton, &QToolButton::clicked, this, [this] {
        if (m_turnRunning) {
            cancelTurn();
        } else {
            sendMessage();
        }
    });

    connect(m_tasks, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index > 0) {
            openTask(m_tasks->itemData(index).toString());
        }
    });

    connect(m_modelSearch, &QLineEdit::textChanged, this, &AcpPanel::filterModels);
    connect(m_modelSearch, &QLineEdit::returnPressed, this, [this] {
        QListWidgetItem* item = m_modelList->currentItem();
        if (!item || !(item->flags() & Qt::ItemIsEnabled)) {
            item = m_modelList->item(0);
        }
        if (item && (item->flags() & Qt::ItemIsEnabled)) {
            m_modelMenu->close();
            applyModelSelection(item->data(Qt::UserRole).toString());
        }
    });
    connect(m_modelList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (!item) {
            return;
        }
        m_modelMenu->close();
        applyModelSelection(item->data(Qt::UserRole).toString());
    });
    connect(m_modelMenu, &QMenu::aboutToShow, this, [this] {
        m_modelSearch->clear();
        filterModels({});
        m_modelSearch->setFocus();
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
    connect(m_thoughtLevels, &QComboBox::currentIndexChanged, this, [this](int) {
        if (!m_client || m_showingHistory) {
            return;
        }
        m_client->setThoughtLevel(m_thoughtLevels->currentData().toString());
    });
}

AcpPanel::~AcpPanel()
{
    stopImportClient();
    if (m_client) {
        m_client->stop();
    }
}

void AcpPanel::setProjectRoot(const QString& root)
{
    m_projectRoot = root;
    if (m_chat) {
        m_chat->setProjectRoot(root);
    }
    m_taskStore = std::make_unique<AgentTaskStore>(root);
    reloadTasks();
}

void AcpPanel::setUseWorktreeEnabled(bool enabled) { m_useWorktreeEnabled = enabled; }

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
        m_modelButton->setEnabled(false);
        m_thoughtLevels->setEnabled(false);
        m_modes->setEnabled(false);
        setStatus(tr("ACP: restricted"));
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

void AcpPanel::cancelTurn()
{
    if (!m_client || !m_turnRunning) {
        return;
    }

    // Ask the agent to cancel the current turn but keep the session alive so
    // the user can keep typing (and queue a follow-up) in the same task.
    m_client->cancelTurn();
    m_queue.clear();
    persistAgentBuffer();
    appendLine(tr("[turn cancelled]"));
    m_currentTask.status = QStringLiteral("stopped");
    saveTask();
    setStatus(tr("ACP: cancelling..."));
}

void AcpPanel::persistAgentBuffer()
{
    if (m_chat) {
        m_chat->finishAgentMessage();
        m_chat->finishThought();
    }
    if (m_agentTextBuffer.isEmpty()) {
        return;
    }
    recordMessage(QStringLiteral("agent"), m_agentTextBuffer);
    m_agentTextBuffer.clear();
}

void AcpPanel::stop()
{
    if (m_client) {
        m_client->stop();
    }
    m_pendingSessionTasks.clear();

    persistAgentBuffer();
    m_turnRunning = false;
    m_turnTaskId.clear();
    m_queue.clear();
    m_pendingAfterResume.clear();
    m_input->setEnabled(false);
    m_sendButton->setEnabled(false);
    updateSendButton();
    setStatus(tr("ACP: stopped"));

    if (!m_currentTask.id.isEmpty()) {
        m_currentTask.status = QStringLiteral("stopped");
        saveTask();
    }
}

void AcpPanel::populateAgents()
{
    m_entries.clear();
    for (const AcpAgentConfig& agent : builtinAcpAgents()) {
        m_entries.append(AgentEntry{agent.name, agent.program, agent.arguments});
    }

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

QString AcpPanel::resolveExecutable(const QString& program) const { return resolveAcpExecutable(program); }

void AcpPanel::startTask()
{
    if (m_restricted) {
        return;
    }
    if (m_composer) {
        m_composer->show();
    }

    // Keep the agent process alive: launchAgent reuses it and only starts a
    // new session, so connected MCP servers (for example chrome-devtools) do
    // not prompt for permission again on every task.
    if (m_client && m_turnRunning) {
        m_client->cancelTurn();
    }
    m_turnRunning = false;
    m_turnTaskId.clear();
    m_queue.clear();
    m_defaultContextEnabled = true;
    m_addedContextFiles.clear();
    m_contextSnippets.clear();
    rebuildContextChips();
    persistAgentBuffer();
    m_agentTextBuffer.clear();
    updateSendButton();
    m_resumeSessionId.clear();
    m_pendingAfterResume.clear();
    m_showingHistory = false;
    m_chat->clear();
    m_input->setEnabled(false);
    m_sendButton->setEnabled(false);
    m_modelButton->setText(tr("Model"));
    m_modelButton->setEnabled(false);
    m_modelList->clear();
    m_modes->clear();
    m_thoughtLevels->clear();
    m_modes->setEnabled(false);
    m_thoughtLevels->setEnabled(false);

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
    if (m_worktreeLabel) {
        m_worktreeLabel->clear();
        m_worktreeLabel->hide();
    }

    const bool useWorktree = m_useWorktreeEnabled && QFileInfo::exists(m_projectRoot + QStringLiteral("/.git"));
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
    setStatus(tr("ACP: creating worktree..."));
    m_git->setRepositoryRoot(m_projectRoot);
    m_git->runCommand(
        {QStringLiteral("worktree"), QStringLiteral("add"), QStringLiteral("-b"), branch, path},
        [this, path, branch](int code, const QByteArray& output, const QByteArray& error) {
            m_newTaskButton->setEnabled(true);
            if (code != 0) {
                appendLine(tr("Worktree failed: %1").arg(QString::fromUtf8(error.isEmpty() ? output : error)));
                launchAgent(m_projectRoot, false);
                return;
            }
            m_worktreePath = path;
            if (m_worktreeLabel) {
                m_worktreeLabel->setText(QFontMetrics(font()).elidedText(QFileInfo(path).fileName(), Qt::ElideMiddle,
                                                                         m_worktreeLabel->maximumWidth()));
                m_worktreeLabel->setToolTip(path);
                m_worktreeLabel->show();
            }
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
        setStatus(tr("ACP: agent not found"));
        return;
    }

    AcpAgentConfig config;
    config.id = entry.name;
    config.name = entry.name;
    config.program = executable;
    config.arguments = entry.arguments;
    config.workingDirectory = workingDirectory;

    // Keep one agent process alive for as long as it can serve the next task.
    // MCP servers (for example chrome-devtools) stay connected with it, so
    // switching tasks does not ask for their permissions again. Zed behaves
    // the same way: one agent process with one ACP session per thread. The
    // task's working directory is passed with each session, so worktree tasks
    // reuse the process too.
    const bool canReuse = m_client && m_client->isInitialized() && m_clientProgram == config.program &&
                          m_clientArguments == config.arguments;
    if (canReuse) {
        if (m_turnRunning) {
            m_client->cancelTurn();
            m_turnRunning = false;
            m_turnTaskId.clear();
            m_queue.clear();
        }
        m_input->setEnabled(false);
        m_sendButton->setEnabled(false);
        updateSendButton();
        m_pendingSessionTasks.append(m_currentTask.id);
        if (!m_resumeSessionId.isEmpty()) {
            m_client->loadSessionById(m_resumeSessionId, workingDirectory);
        } else {
            m_client->startNewSession(workingDirectory);
        }
        if (m_readyTimer) {
            m_readyTimer->start();
        }
        return;
    }

    m_clientProgram = config.program;
    m_clientArguments = config.arguments;

    // This client cannot serve the new launch, so retire it. Leaving it alive
    // would let its late ready/stateChanged signals clear the pending launch
    // queue of the new client (and drop the message waiting to be sent), and
    // its agent process would keep running with its MCP servers connected.
    if (m_client) {
        m_client->disconnect(this);
        m_client->stop();
        m_client->deleteLater();
        m_client = nullptr;
    }
    m_pendingSessionTasks.clear();

    m_client = new AcpClient(this);
    m_client->setResumeSessionId(m_resumeSessionId, workingDirectory);
    connect(m_client, &AcpClient::ready, this, [this](const QString& sessionId) {
        if (m_readyTimer) {
            m_readyTimer->stop();
        }

        // Responses arrive in request order, so the oldest pending launch owns
        // this session. The user may have switched tasks while it was loading.
        const QString taskId = m_pendingSessionTasks.isEmpty() ? m_currentTask.id : m_pendingSessionTasks.takeFirst();
        if (!taskId.isEmpty() && taskId != m_currentTask.id) {
            for (AgentTask& task : m_savedTasks) {
                if (task.id != taskId) {
                    continue;
                }
                task.sessionId = sessionId;
                task.status = QStringLiteral("ready");
                if (m_taskStore) {
                    m_taskStore->save(task);
                }
                break;
            }
            return;
        }

        m_input->setEnabled(true);
        m_sendButton->setEnabled(true);
        updateSendButton();
        m_resumeSessionId.clear();

        m_currentTask.sessionId = sessionId;
        m_currentTask.status = QStringLiteral("ready");
        saveTask();
        updateModelCombos();
        if (!m_pendingAfterResume.isEmpty() && m_client) {
            const QString next = m_pendingAfterResume;
            m_pendingAfterResume.clear();
            m_turnRunning = true;
            m_turnTaskId = m_currentTask.id;
            updateSendButton();
            m_chat->addUserMessage(next);
            recordMessage(QStringLiteral("user"), next);
            m_client->sendPrompt(promptWithContext(next), imageContextFiles());
        } else {
            reloadTasks(m_currentTask.id);
        }
    });
    connect(m_client, &AcpClient::messageChunk, this, [this](const QString& text) {
        m_agentTextBuffer.append(text);
        m_chat->appendAgentChunk(text);
    });
    connect(m_client, &AcpClient::thoughtChunk, this,
            [this](const QString& text) { m_chat->appendThoughtChunk(text); });
    connect(m_client, &AcpClient::toolCallStarted, this,
            [this](const QString& id, const QString& title, const QString& kind, const QString& status) {
                m_chat->addToolCall(id, title, QStringLiteral("%1 · %2").arg(kind, status));
            });
    connect(m_client, &AcpClient::toolCallUpdated, this,
            [this](const QString& id, const QString& title, const QString& status) {
                m_chat->addToolCall(id, title, status);
            });
    connect(m_client, &AcpClient::subagentUpdate, this, [this](const QJsonObject& update) {
        const QString kind = update.value(QStringLiteral("sessionUpdate")).toString();
        const QString id =
            update.value(QStringLiteral("subagentId")).toString(update.value(QStringLiteral("id")).toString());
        if (kind.endsWith(QStringLiteral("message_chunk"))) {
            const QJsonObject content = update.value(QStringLiteral("content")).toObject();
            m_chat->addNotice(QStringLiteral("[subagent %1] ").arg(id) +
                              content.value(QStringLiteral("text")).toString());
        } else {
            m_chat->addNotice(QStringLiteral("[subagent %1] %2").arg(id, kind));
        }
    });
    connect(m_client, &AcpClient::permissionRequested, this, &AcpPanel::handlePermission);
    connect(m_client, &AcpClient::promptFinished, this, [this](const QString& reason) {
        if (!m_turnTaskId.isEmpty() && m_turnTaskId != m_currentTask.id) {
            // The task was switched while this turn was running. Its result
            // must not touch the task now shown in the panel.
            m_turnTaskId.clear();
            return;
        }
        m_turnTaskId.clear();
        persistAgentBuffer();
        appendLine(tr("[turn finished: %1]").arg(reason));

        m_turnRunning = false;
        m_currentTask.status = QStringLiteral("ready");
        saveTask();
        m_reviewButton->setEnabled(true);

        if (!m_queue.isEmpty() && m_client) {
            const QString next = m_queue.takeFirst();
            m_chat->addUserMessage(next);
            recordMessage(QStringLiteral("user"), next);
            m_turnRunning = true;
            m_turnTaskId = m_currentTask.id;
            m_client->sendPrompt(promptWithContext(next), imageContextFiles());
        } else {
            reloadTasks(m_currentTask.id);
        }
        updateSendButton();
    });
    connect(m_client, &AcpClient::stateChanged, this, [this](const QString& state) {
        if (state == QStringLiteral("error") || state == QStringLiteral("stopped")) {
            m_pendingSessionTasks.clear();
            setStatus(tr("ACP: %1").arg(state));
            if (m_readyTimer) {
                m_readyTimer->stop();
            }
            if (!m_pendingAfterResume.isEmpty()) {
                m_input->setPlainText(m_pendingAfterResume);
                m_pendingAfterResume.clear();
            }
            m_currentTask.status = state;
            saveTask();
        } else if (state == QStringLiteral("ready")) {
            setStatus({});
        }
    });
    connect(m_client, &AcpClient::modelsChanged, this, &AcpPanel::updateModelCombos);
    connect(m_client, &AcpClient::modesChanged, this, &AcpPanel::updateModelCombos);
    connect(m_client, &AcpClient::thoughtLevelsChanged, this, &AcpPanel::updateModelCombos);
    connect(m_client, &AcpClient::logMessage, this,
            [this](const QString& message) { appendLine(QStringLiteral("[log] ") + message); });
    connect(m_client, &AcpClient::fileRead, this,
            [this](const QString& path) { appendLine(QStringLiteral("[fs] read %1").arg(path)); });
    connect(m_client, &AcpClient::fileWritten, this,
            [this](const QString& path) { appendLine(QStringLiteral("[fs] write %1").arg(path)); });

    m_pendingSessionTasks.append(m_currentTask.id);
    QString error;
    if (!m_client->start(config, &error)) {
        m_pendingSessionTasks.removeLast();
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
    const QString text = m_input->toPlainText().trimmed();
    if (text.isEmpty()) {
        return;
    }

    if (m_showingHistory) {
        if (!m_resumeButton || !m_resumeButton->isEnabled()) {
            return;
        }
        m_input->clear();
        m_pendingAfterResume = text;
        resumeTask();
        return;
    }

    if (!m_client) {
        return;
    }

    m_input->clear();

    if (m_turnRunning) {
        m_queue.append(text);
        appendLine(tr("Queued: %1").arg(text));
        return;
    }

    m_turnRunning = true;
    m_turnTaskId = m_currentTask.id;
    updateSendButton();
    m_chat->addUserMessage(text);

    // The first prompt is the best title available without asking the model
    // for one, so use it instead of leaving "Task HH:mm:ss" in history.
    const bool firstPrompt =
        std::none_of(m_currentTask.messages.cbegin(), m_currentTask.messages.cend(),
                     [](const AgentTaskMessage& message) { return message.role == QStringLiteral("user"); });
    if (firstPrompt) {
        m_currentTask.name = summarizeTaskName(text);
    }

    recordMessage(QStringLiteral("user"), text);
    if (firstPrompt) {
        reloadTasks(m_currentTask.id);
    }
    m_client->sendPrompt(promptWithContext(text), imageContextFiles());
}

void AcpPanel::setActiveFile(const QString& path)
{
    const QString absolute = path.isEmpty() ? QString() : QFileInfo(path).absoluteFilePath();
    if (absolute == m_activeFile) {
        return;
    }
    m_activeFile = absolute;
    rebuildContextChips();
}

void AcpPanel::addContextFile(const QString& path)
{
    const QString absolute = QFileInfo(path).absoluteFilePath();
    if (absolute.isEmpty() || contextFiles().contains(absolute)) {
        return;
    }
    m_addedContextFiles.append(absolute);
    rebuildContextChips();
}

void AcpPanel::addContextSnippet(const QString& path, const QString& text, int startLine, int endLine)
{
    if (path.isEmpty() || text.isEmpty()) {
        return;
    }
    m_contextSnippets.append(ContextSnippet{path, text, startLine, endLine});
    rebuildContextChips();
}

void AcpPanel::removeContextFile(const QString& path)
{
    if (m_defaultContextEnabled && path == m_activeFile) {
        m_defaultContextEnabled = false;
    }
    m_addedContextFiles.removeAll(path);
    rebuildContextChips();
}

QStringList AcpPanel::contextFiles() const
{
    QStringList files;
    if (m_defaultContextEnabled && !m_activeFile.isEmpty()) {
        files.append(m_activeFile);
    }
    for (const QString& file : m_addedContextFiles) {
        if (!files.contains(file)) {
            files.append(file);
        }
    }
    return files;
}

QString AcpPanel::promptWithContext(const QString& text) const
{
    const QStringList images = imageContextFiles();
    QStringList textFiles;
    for (const QString& file : contextFiles()) {
        if (!images.contains(file)) {
            textFiles.append(file);
        }
    }

    QString prompt;
    if (!textFiles.isEmpty()) {
        prompt += tr("Context files:") + QLatin1Char('\n');
        for (const QString& file : textFiles) {
            prompt += QStringLiteral("- ") + file + QLatin1Char('\n');
        }
    }

    for (const ContextSnippet& snippet : m_contextSnippets) {
        if (!prompt.isEmpty()) {
            prompt += QLatin1Char('\n');
        }
        prompt += tr("[Selection from %1, lines %2-%3]")
                      .arg(snippet.path)
                      .arg(snippet.startLine + 1)
                      .arg(snippet.endLine + 1) +
                  QLatin1Char('\n');
        prompt += snippet.text + QLatin1Char('\n');
        prompt += tr("[End selection]") + QLatin1Char('\n');
    }

    if (prompt.isEmpty()) {
        return text;
    }
    return prompt + QLatin1Char('\n') + text;
}

QStringList AcpPanel::imageContextFiles() const
{
    QStringList images;
    const QMimeDatabase mimeDatabase;
    for (const QString& file : contextFiles()) {
        if (mimeDatabase.mimeTypeForFile(file).name().startsWith(QStringLiteral("image/"))) {
            images.append(file);
        }
    }
    return images;
}

void AcpPanel::rebuildContextChips()
{
    if (!m_contextLayout || !m_contextBar) {
        return;
    }

    while (QLayoutItem* item = m_contextLayout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->deleteLater();
        }
        delete item;
    }

    for (const QString& file : contextFiles()) {
        auto* chip = new QFrame(m_contextBar);
        chip->setObjectName(QStringLiteral("ContextChip"));
        auto* chipLayout = new QHBoxLayout(chip);
        chipLayout->setContentsMargins(6, 1, 2, 1);
        chipLayout->setSpacing(2);

        auto* label = new QLabel(QFileInfo(file).fileName(), chip);
        label->setObjectName(QStringLiteral("acpContextFile"));
        label->setToolTip(file);
        chipLayout->addWidget(label);

        auto* remove = new QToolButton(chip);
        remove->setObjectName(QStringLiteral("acpContextRemove"));
        remove->setText(QStringLiteral("×"));
        remove->setAutoRaise(true);
        remove->setToolTip(tr("Remove from context"));
        connect(remove, &QToolButton::clicked, this, [this, file] { removeContextFile(file); });
        chipLayout->addWidget(remove);

        m_contextLayout->addWidget(chip);
    }

    for (int index = 0; index < m_contextSnippets.size(); ++index) {
        const ContextSnippet snippet = m_contextSnippets.at(index);
        auto* chip = new QFrame(m_contextBar);
        chip->setObjectName(QStringLiteral("ContextChip"));
        auto* chipLayout = new QHBoxLayout(chip);
        chipLayout->setContentsMargins(6, 1, 2, 1);
        chipLayout->setSpacing(2);

        auto* label = new QLabel(
            QStringLiteral("%1:%2").arg(QFileInfo(snippet.path).fileName()).arg(snippet.startLine + 1), chip);
        label->setObjectName(QStringLiteral("acpContextSnippet"));
        label->setToolTip(snippet.text.left(400));
        chipLayout->addWidget(label);

        auto* remove = new QToolButton(chip);
        remove->setObjectName(QStringLiteral("acpContextRemove"));
        remove->setText(QStringLiteral("×"));
        remove->setAutoRaise(true);
        remove->setToolTip(tr("Remove from context"));
        connect(remove, &QToolButton::clicked, this, [this, index] {
            if (index >= 0 && index < m_contextSnippets.size()) {
                m_contextSnippets.removeAt(index);
            }
            rebuildContextChips();
        });
        chipLayout->addWidget(remove);

        m_contextLayout->addWidget(chip);
    }

    auto* addButton = new QToolButton(m_contextBar);
    addButton->setObjectName(QStringLiteral("acpContextAdd"));
    addButton->setText(QStringLiteral("+"));
    addButton->setAutoRaise(true);
    addButton->setToolTip(tr("Add files to context"));
    connect(addButton, &QToolButton::clicked, this, [this] {
        const QStringList paths = QFileDialog::getOpenFileNames(this, tr("Add Files to Context"), m_projectRoot);
        for (const QString& path : paths) {
            addContextFile(path);
        }
    });
    m_contextLayout->addWidget(addButton);
    m_contextLayout->addStretch(1);
}

void AcpPanel::appendLine(const QString& text)
{
    if (m_chat) {
        m_chat->addNotice(text);
    }
}

void AcpPanel::setStatus(const QString& text)
{
    if (!m_status) {
        return;
    }
    m_status->setText(text);
    m_status->setVisible(!text.isEmpty() && text != tr("ACP: idle"));
}

void AcpPanel::updateSendButton()
{
    if (!m_sendButton) {
        return;
    }
    const QString iconName = m_turnRunning ? QStringLiteral("stop") : QStringLiteral("run");
    const QString tooltip = m_turnRunning ? tr("Stop") : tr("Send");
    m_sendButton->setIcon(IconRegistry::instance().icon(iconName));
    m_sendButton->setToolTip(tooltip);
    m_sendButton->setAccessibleName(tooltip);
}

void AcpPanel::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragEnterEvent(event);
}

void AcpPanel::dropEvent(QDropEvent* event)
{
    if (!event->mimeData()->hasUrls()) {
        QWidget::dropEvent(event);
        return;
    }

    for (const QUrl& url : event->mimeData()->urls()) {
        const QString path = url.toLocalFile();
        if (url.isLocalFile() && QFileInfo(path).isFile()) {
            addContextFile(path);
        }
    }
    event->acceptProposedAction();
}

bool AcpPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (m_input && (watched == m_input || watched == m_input->viewport()) &&
        (event->type() == QEvent::DragEnter || event->type() == QEvent::Drop)) {
        const QMimeData* mimeData = event->type() == QEvent::DragEnter
                                        ? static_cast<QDragEnterEvent*>(event)->mimeData()
                                        : static_cast<QDropEvent*>(event)->mimeData();
        if (mimeData && mimeData->hasUrls()) {
            if (event->type() == QEvent::DragEnter) {
                static_cast<QDragEnterEvent*>(event)->acceptProposedAction();
            } else {
                for (const QUrl& url : mimeData->urls()) {
                    const QString path = url.toLocalFile();
                    if (url.isLocalFile() && QFileInfo(path).isFile()) {
                        addContextFile(path);
                    }
                }
                static_cast<QDropEvent*>(event)->acceptProposedAction();
            }
            return true;
        }
    }

    if (watched == m_input && event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if ((keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) &&
            !(keyEvent->modifiers() & Qt::ShiftModifier)) {
            sendMessage();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

namespace {

// Returns the optionId of the first option whose ACP kind is wanted.
QString permissionOptionId(const QJsonArray& options, const QStringList& kinds)
{
    for (const QString& kind : kinds) {
        for (const QJsonValue& value : options) {
            const QJsonObject option = value.toObject();
            if (option.value(QStringLiteral("kind")).toString() == kind) {
                return option.value(QStringLiteral("optionId")).toString();
            }
        }
    }
    return {};
}

} // namespace

void AcpPanel::handlePermission(const QJsonValue& requestId, const QJsonObject& toolCall, const QJsonArray& options)
{
    Q_UNUSED(toolCall);

    // Permission decisions belong to the agent's own rules (opencode.jsonc).
    // A request that still reaches Loom is answered with an allow option so
    // the turn is never blocked on a dialog.
    QString reply = permissionOptionId(options, {QStringLiteral("allow_once"), QStringLiteral("allow_always")});
    if (reply.isEmpty()) {
        reply = permissionOptionId(options, {QStringLiteral("reject_once"), QStringLiteral("reject_always")});
    }
    if (m_client && !reply.isEmpty()) {
        m_client->respondPermission(requestId, reply);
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
    if (m_composer) {
        m_composer->show();
    }

    m_chat->clear();
    for (const AgentTaskMessage& message : task.messages) {
        if (message.role == QStringLiteral("user")) {
            m_chat->addUserMessage(message.text);
        } else {
            m_chat->addAgentMessage(message.text);
        }
    }

    bool agentAvailable = false;
    for (const AgentEntry& entry : m_entries) {
        if (entry.name == task.agentName) {
            agentAvailable = true;
        }
    }

    const bool canResume = !m_restricted && !task.sessionId.isEmpty() && agentAvailable;
    m_resumeButton->setEnabled(canResume);
    m_input->setEnabled(canResume);
    m_sendButton->setEnabled(canResume);
    updateSendButton();
    m_modelButton->setEnabled(false);
    m_thoughtLevels->setEnabled(false);
    m_modes->setEnabled(false);
    setStatus(canResume ? tr("ACP: history (%1) - type to continue").arg(task.status)
                        : tr("ACP: history (%1)").arg(task.status));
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

    m_agents->setCurrentIndex(index);
    m_resumeSessionId = m_currentTask.sessionId;
    m_showingHistory = false;
    m_turnRunning = false;
    m_turnTaskId.clear();
    m_queue.clear();
    m_input->setEnabled(false);
    m_sendButton->setEnabled(false);
    updateSendButton();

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

    const QSignalBlocker modeBlocker(m_modes);
    const QSignalBlocker thoughtBlocker(m_thoughtLevels);

    QString currentModelName;
    for (const QJsonValue& value : m_client->availableModels()) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("modelId")).toString() == m_client->currentModelId()) {
            currentModelName = object.value(QStringLiteral("name")).toString();
            break;
        }
    }

    const QString currentId = m_client->currentModelId();
    const QString shortName = currentId.section(QLatin1Char('/'), -1);
    m_modelButton->setText(shortName.isEmpty() ? tr("Model") : shortName);
    m_modelButton->setToolTip(currentModelName.isEmpty() ? currentId : currentModelName);
    m_modelButton->setEnabled(!m_client->availableModels().isEmpty());
    filterModels(m_modelSearch ? m_modelSearch->text() : QString());

    m_modes->clear();
    for (const QJsonValue& value : m_client->availableModes()) {
        const QJsonObject object = value.toObject();
        const QString id = object.value(QStringLiteral("modeId")).toString();
        m_modes->addItem(object.value(QStringLiteral("name")).toString(id), id);
    }
    int modeIndex = m_modes->findData(m_client->currentModeId());
    if (modeIndex < 0 && !m_client->currentModeId().isEmpty()) {
        m_modes->addItem(m_client->currentModeId(), m_client->currentModeId());
        modeIndex = m_modes->count() - 1;
    }
    m_modes->setCurrentIndex(modeIndex);
    m_modes->setEnabled(m_modes->count() > 0);

    m_thoughtLevels->clear();
    for (const QJsonValue& value : m_client->availableThoughtLevels()) {
        const QJsonObject object = value.toObject();
        const QString id = object.value(QStringLiteral("levelId")).toString();
        m_thoughtLevels->addItem(object.value(QStringLiteral("name")).toString(id), id);
    }
    int thoughtIndex = m_thoughtLevels->findData(m_client->currentThoughtLevelId());
    if (thoughtIndex < 0 && !m_client->currentThoughtLevelId().isEmpty()) {
        m_thoughtLevels->addItem(m_client->currentThoughtLevelId(), m_client->currentThoughtLevelId());
        thoughtIndex = m_thoughtLevels->count() - 1;
    }
    m_thoughtLevels->setCurrentIndex(thoughtIndex);
    m_thoughtLevels->setEnabled(m_thoughtLevels->count() > 0);
    m_thoughtLevels->setVisible(m_thoughtLevels->count() > 0);

    m_modes->setVisible(m_modes->count() > 0);
}

void AcpPanel::filterModels(const QString& text)
{
    if (!m_modelList || !m_client) {
        return;
    }

    m_modelList->clear();
    const QString needle = text.trimmed();
    for (const QJsonValue& value : m_client->availableModels()) {
        const QJsonObject object = value.toObject();
        const QString id = object.value(QStringLiteral("modelId")).toString();
        const QString name = object.value(QStringLiteral("name")).toString(id);
        if (!needle.isEmpty() && !name.contains(needle, Qt::CaseInsensitive) &&
            !id.contains(needle, Qt::CaseInsensitive)) {
            continue;
        }

        auto* item = new QListWidgetItem(name, m_modelList);
        item->setData(Qt::UserRole, id);
        item->setToolTip(id);
        if (id == m_client->currentModelId()) {
            m_modelList->setCurrentItem(item);
        }
    }

    if (m_modelList->count() == 0) {
        auto* empty = new QListWidgetItem(tr("No matching models"), m_modelList);
        empty->setFlags(Qt::NoItemFlags);
    }
}

void AcpPanel::applyModelSelection(const QString& modelId)
{
    if (!m_client || m_showingHistory || modelId.isEmpty()) {
        return;
    }
    m_client->setModel(modelId);
    m_currentTask.modelId = modelId;
    saveTask();
}

void AcpPanel::openTask(const QString& id)
{
    if (id.isEmpty()) {
        return;
    }
    for (const AgentTask& task : m_savedTasks) {
        if (task.id != id) {
            continue;
        }
        if (m_currentTask.id == id) {
            return;
        }
        if (m_turnRunning) {
            if (QMessageBox::question(this, tr("Switch Task"), tr("Stop the running agent and open this task?"),
                                      QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
                reloadTasks(m_currentTask.id);
                return;
            }
            // Cancel the running turn but keep the process alive: the next
            // task switches the ACP session, and MCP connections such as
            // chrome-devtools stay connected. A session that is still
            // starting finishes in the background and is saved by task id.
            if (m_client) {
                m_client->cancelTurn();
                m_client->clearSession();
            }
            persistAgentBuffer();
            m_turnRunning = false;
            m_turnTaskId.clear();
            m_queue.clear();
            m_currentTask.status = QStringLiteral("stopped");
            saveTask();
            updateSendButton();
        }
        showTask(task);
        return;
    }
}

void AcpPanel::importSessions()
{
    if (m_restricted) {
        return;
    }

    const int index = m_agents->currentIndex();
    if (index < 0 || index >= m_entries.size()) {
        return;
    }

    const AgentEntry entry = m_entries.at(index);
    const QString executable = resolveExecutable(entry.program);
    if (executable.isEmpty()) {
        appendLine(
            tr("Agent executable not found: %1\nSet an absolute command in Settings > Agents.").arg(entry.program));
        return;
    }

    stopImportClient();
    m_importAgentName = entry.name;
    m_importClient = new AcpClient(this);

    connect(m_importClient, &AcpClient::sessionsListed, this, [this](const QJsonArray& sessions) {
        QStringList items;
        QVector<QJsonObject> listed;
        for (const QJsonValue& value : sessions) {
            const QJsonObject session = value.toObject();
            if (session.value(QStringLiteral("sessionId")).toString().isEmpty()) {
                continue;
            }
            QString title = session.value(QStringLiteral("title")).toString();
            if (title.isEmpty()) {
                title = tr("Untitled session");
            }
            const QDateTime updated =
                QDateTime::fromString(session.value(QStringLiteral("updatedAt")).toString(), Qt::ISODate);
            const QString when = updated.isValid() ? updated.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                                                   : session.value(QStringLiteral("updatedAt")).toString();
            items.append(when.isEmpty() ? title : QStringLiteral("%1  ·  %2").arg(title, when));
            listed.append(session);
        }

        if (items.isEmpty()) {
            appendLine(tr("No agent sessions found for this project"));
            stopImportClient();
            return;
        }

        bool ok = false;
        const QString chosen = QInputDialog::getItem(
            this, tr("Import Agent Session"), tr("Sessions stored by %1 for this project:").arg(m_importAgentName),
            items, 0, false, &ok);
        const int chosenIndex = items.indexOf(chosen);
        const QJsonObject session = ok && chosenIndex >= 0 ? listed.at(chosenIndex) : QJsonObject{};
        stopImportClient();
        if (!session.isEmpty()) {
            importSession(session);
        }
    });
    connect(m_importClient, &AcpClient::sessionListFailed, this, [this](const QString& error) {
        appendLine(tr("Could not list agent sessions: %1").arg(error));
        stopImportClient();
    });

    AcpAgentConfig config;
    config.id = entry.name;
    config.name = entry.name;
    config.program = executable;
    config.arguments = entry.arguments;
    config.workingDirectory = m_projectRoot;

    QString error;
    if (!m_importClient->start(config, &error)) {
        appendLine(tr("Failed to start: %1").arg(error));
        stopImportClient();
        return;
    }
    m_importClient->requestSessionList(m_projectRoot);
}

void AcpPanel::importSession(const QJsonObject& session)
{
    const QString sessionId = session.value(QStringLiteral("sessionId")).toString();
    if (sessionId.isEmpty()) {
        return;
    }

    // A session imported before is just another task.
    for (const AgentTask& task : m_savedTasks) {
        if (task.sessionId == sessionId) {
            openTask(task.id);
            return;
        }
    }

    if (m_turnRunning || (m_client && m_client->isReady())) {
        if (QMessageBox::question(this, tr("Switch Task"), tr("Stop the running agent and open this task?"),
                                  QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        stop();
    }

    AgentTask task;
    task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    task.name = session.value(QStringLiteral("title")).toString();
    if (task.name.isEmpty()) {
        task.name = tr("Imported session %1").arg(sessionId.left(8));
    }
    task.agentName = m_importAgentName;
    task.workingDirectory = session.value(QStringLiteral("cwd")).toString(m_projectRoot);
    task.sessionId = sessionId;
    task.status = QStringLiteral("imported");
    task.createdAt = QDateTime::currentDateTimeUtc();
    task.updatedAt = task.createdAt;

    QString error;
    if (!m_taskStore || !m_taskStore->save(task, &error)) {
        appendLine(tr("Could not save imported task: %1").arg(error));
        return;
    }

    reloadTasks(task.id);
    showTask(task);
    resumeTask();
}

void AcpPanel::stopImportClient()
{
    if (!m_importClient) {
        return;
    }
    m_importClient->stop();
    m_importClient->deleteLater();
    m_importClient = nullptr;
}

void AcpPanel::rebuildOverflowMenu()
{
    if (!m_overflowMenu) {
        return;
    }
    m_overflowMenu->clear();

    QMenu* history = m_overflowMenu->addMenu(tr("History"));
    history->setEnabled(!m_savedTasks.isEmpty());
    for (const AgentTask& task : m_savedTasks) {
        QAction* action = history->addAction(QStringLiteral("%1 [%2]").arg(task.name, task.status));
        action->setCheckable(true);
        action->setChecked(task.id == m_currentTask.id);
        connect(action, &QAction::triggered, this, [this, id = task.id] { openTask(id); });
    }
    if (m_savedTasks.isEmpty()) {
        QAction* empty = history->addAction(tr("No saved tasks"));
        empty->setEnabled(false);
    }

    QAction* import = m_overflowMenu->addAction(tr("Import Agent Session..."));
    import->setEnabled(!m_restricted);
    connect(import, &QAction::triggered, this, &AcpPanel::importSessions);

    m_overflowMenu->addSeparator();

    QAction* review = m_overflowMenu->addAction(tr("Review Changes"));
    review->setEnabled(!m_activeTaskDirectory.isEmpty());
    connect(review, &QAction::triggered, this, &AcpPanel::reviewChanges);

    QAction* resume = m_overflowMenu->addAction(tr("Resume"));
    resume->setEnabled(!m_currentTask.sessionId.isEmpty());
    connect(resume, &QAction::triggered, this, &AcpPanel::resumeTask);

    QAction* remove = m_overflowMenu->addAction(tr("Delete Task"));
    remove->setEnabled(!m_currentTask.id.isEmpty());
    connect(remove, &QAction::triggered, this, &AcpPanel::deleteSelectedTask);
}

void AcpPanel::deleteSelectedTask()
{
    const QString id = m_currentTask.id;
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
        m_chat->clear();
        if (m_composer) {
            m_composer->hide();
        }
    }
    reloadTasks();
}

} // namespace loom
