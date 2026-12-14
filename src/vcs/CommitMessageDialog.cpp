// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/CommitMessageDialog.h"

#include "acp/AcpClient.h"
#include "settings/Settings.h"
#include "workbench/components/Ui.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QVBoxLayout>

namespace loom {

namespace {

constexpr int kMaxContextCharacters = 40000;

} // namespace

CommitMessageDialog::CommitMessageDialog(const QString& projectRoot, const QString& context, QWidget* parent)
    : QDialog(parent), m_projectRoot(projectRoot), m_context(context)
{
    setWindowTitle(tr("Generate Commit Message"));
    resize(520, 300);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    auto* form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(4);

    m_agentConfigs = builtinAcpAgents();
    QString custom = SettingsService::instance().settings().customAgentCommand;
    if (custom.isEmpty()) {
        custom = qEnvironmentVariable("LOOM_ACP_AGENT");
    }
    if (!custom.isEmpty()) {
        const QStringList parts = QProcess::splitCommand(custom);
        if (!parts.isEmpty()) {
            m_agentConfigs.append(
                AcpAgentConfig{QStringLiteral("custom"), QStringLiteral("Custom"), parts.first(), parts.mid(1), {}});
        }
    }

    m_agents = ui::comboBox({}, this);
    m_agents->setObjectName(QStringLiteral("commitMessageAgent"));
    for (const AcpAgentConfig& agent : m_agentConfigs) {
        m_agents->addItem(agent.name);
    }
    form->addRow(tr("Agent"), m_agents);

    m_models = ui::comboBox({}, this);
    m_models->setObjectName(QStringLiteral("commitMessageModel"));
    m_models->setEnabled(false);
    form->addRow(tr("Model"), m_models);
    layout->addLayout(form);

    m_status = ui::label({}, ui::LabelRole::Hint, this);
    m_status->setObjectName(QStringLiteral("commitMessageStatus"));
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    auto* contextLabel =
        ui::label(tr("%1 characters of diff will be sent.").arg(qMin(context.size(), kMaxContextCharacters)),
                  ui::LabelRole::Hint, this);
    layout->addWidget(contextLabel);
    layout->addStretch(1);

    m_buttons = ui::dialogButtons(this, QDialogButtonBox::Cancel);
    m_generateButton = m_buttons->addButton(tr("Generate"), QDialogButtonBox::AcceptRole);
    m_generateButton->setEnabled(false);
    layout->addWidget(m_buttons);

    connect(m_agents, &QComboBox::currentIndexChanged, this, [this](int) { startAgent(); });
    connect(m_generateButton, &QPushButton::clicked, this, &CommitMessageDialog::generate);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &CommitMessageDialog::reject);

    startAgent();
}

CommitMessageDialog::~CommitMessageDialog() { stopAgent(); }

QString CommitMessageDialog::message() const { return m_message; }

void CommitMessageDialog::startAgent()
{
    stopAgent();

    const int index = m_agents->currentIndex();
    if (index < 0 || index >= m_agentConfigs.size()) {
        return;
    }

    AcpAgentConfig config = m_agentConfigs.at(index);
    config.workingDirectory = m_projectRoot;

    const int generation = ++m_generation;
    m_client = new AcpClient(this);
    connect(m_client, &AcpClient::ready, this, [this, generation, config](const QString&) {
        if (generation != m_generation) {
            return;
        }
        m_status->setText(tr("Connected to %1.").arg(config.name));
        updateModelList();
        m_generateButton->setEnabled(true);
    });
    connect(m_client, &AcpClient::messageChunk, this, [this, generation](const QString& text) {
        if (generation == m_generation) {
            m_buffer.append(text);
        }
    });
    connect(m_client, &AcpClient::promptFinished, this, [this, generation](const QString&) {
        if (generation != m_generation) {
            return;
        }
        m_message = cleanMessage(m_buffer);
        m_buffer.clear();
        if (m_message.isEmpty()) {
            m_status->setText(tr("The agent returned an empty message."));
            m_generateButton->setEnabled(true);
            return;
        }
        accept();
    });
    connect(m_client, &AcpClient::permissionRequested, this, &CommitMessageDialog::handlePermission);
    connect(m_client, &AcpClient::stateChanged, this, [this, generation](const QString& state) {
        if (generation == m_generation && state == QStringLiteral("error")) {
            m_status->setText(tr("The agent stopped unexpectedly."));
            m_generateButton->setEnabled(false);
        }
    });
    connect(m_client, &AcpClient::logMessage, this, [this, generation](const QString& message) {
        if (generation == m_generation && !message.isEmpty()) {
            m_status->setText(message);
        }
    });

    QString error;
    if (!m_client->start(config, &error)) {
        m_status->setText(error.isEmpty() ? tr("Could not start %1.").arg(config.name) : error);
        m_generateButton->setEnabled(false);
        return;
    }

    m_status->setText(tr("Starting %1...").arg(config.name));
    m_models->clear();
    m_models->setEnabled(false);
    m_generateButton->setEnabled(false);
}

void CommitMessageDialog::stopAgent()
{
    ++m_generation;
    if (m_client) {
        m_client->stop();
        m_client->deleteLater();
        m_client = nullptr;
    }
}

void CommitMessageDialog::updateModelList()
{
    m_models->clear();
    if (!m_client) {
        return;
    }

    for (const QJsonValue& value : m_client->availableModels()) {
        const QJsonObject object = value.toObject();
        const QString id = object.value(QStringLiteral("modelId")).toString();
        if (id.isEmpty()) {
            continue;
        }
        m_models->addItem(object.value(QStringLiteral("name")).toString(id), id);
    }

    const int current = m_models->findData(m_client->currentModelId());
    if (current >= 0) {
        m_models->setCurrentIndex(current);
    }
    m_models->setEnabled(m_models->count() > 0);
}

void CommitMessageDialog::generate()
{
    if (!m_client || !m_client->isReady()) {
        return;
    }

    const QString model = m_models->currentData().toString();
    if (!model.isEmpty() && model != m_client->currentModelId()) {
        m_client->setModel(model);
    }

    m_buffer.clear();
    m_generateButton->setEnabled(false);
    m_status->setText(tr("Generating..."));
    m_client->sendPrompt(prompt());
}

void CommitMessageDialog::handlePermission(const QJsonValue& requestId, const QJsonObject& toolCall,
                                           const QJsonArray& options)
{
    // Generation must not touch the project, so deny any tool request. Prefer
    // an explicit reject option and fall back to the last one.
    QString optionId;
    for (const QJsonValue& value : options) {
        const QJsonObject option = value.toObject();
        const QString id = option.value(QStringLiteral("optionId")).toString();
        const QString kind = option.value(QStringLiteral("kind")).toString();
        const QString name = option.value(QStringLiteral("name")).toString();
        if (kind.startsWith(QStringLiteral("reject")) || id.contains(QStringLiteral("reject"), Qt::CaseInsensitive) ||
            name.contains(QStringLiteral("reject"), Qt::CaseInsensitive) ||
            name.contains(QStringLiteral("deny"), Qt::CaseInsensitive)) {
            optionId = id;
            break;
        }
    }
    m_status->setText(tr("Denied a tool request: %1").arg(toolCall.value(QStringLiteral("title")).toString()));
    if (!m_client) {
        return;
    }
    if (optionId.isEmpty()) {
        // No explicit reject option: cancel the turn rather than allow a tool.
        m_client->cancelTurn();
    } else {
        m_client->respondPermission(requestId, optionId);
    }
}

QString CommitMessageDialog::prompt() const
{
    QString context = m_context;
    if (context.size() > kMaxContextCharacters) {
        context = context.left(kMaxContextCharacters) + QStringLiteral("\n... (truncated)");
    }

    return tr("Write a git commit message for the changes below. Reply with the commit message only, "
              "without markdown fences or explanations. Use a short imperative subject line, then an "
              "optional body. Do not modify any files and do not run commands.\n\n%1")
        .arg(context);
}

QString CommitMessageDialog::cleanMessage(const QString& text)
{
    QString message = text.trimmed();
    if (message.startsWith(QStringLiteral("```"))) {
        const int firstBreak = message.indexOf(QLatin1Char('\n'));
        if (firstBreak >= 0) {
            message = message.mid(firstBreak + 1);
        }
        if (message.endsWith(QStringLiteral("```"))) {
            message.chop(3);
        }
    }
    return message.trimmed();
}

void CommitMessageDialog::reject()
{
    stopAgent();
    QDialog::reject();
}

} // namespace loom
