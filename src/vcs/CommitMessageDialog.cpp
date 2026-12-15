// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/CommitMessageDialog.h"

#include "acp/AcpClient.h"
#include "settings/Settings.h"
#include "workbench/components/Ui.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace loom {

namespace {

constexpr int kMaxContextCharacters = 40000;

QString agentDisplayName(const QString& agentId)
{
    for (const AcpAgentConfig& agent : builtinAcpAgents()) {
        if (agent.id == agentId) {
            return agent.name;
        }
    }
    if (agentId == QStringLiteral("custom")) {
        return QStringLiteral("Custom");
    }
    return {};
}

} // namespace

QString defaultCommitMessagePrompt()
{
    return QCoreApplication::translate(
        "CommitMessageDialog", "Write a git commit message for the changes below. Reply with the commit message only, "
                               "without markdown fences or explanations. Use a short imperative subject line, then an "
                               "optional body. Do not modify any files and do not run commands.");
}

QVector<AcpAgentConfig> commitMessageAgentConfigs()
{
    QVector<AcpAgentConfig> configs = builtinAcpAgents();

    QString custom = SettingsService::instance().settings().customAgentCommand;
    if (custom.isEmpty()) {
        custom = qEnvironmentVariable("LOOM_ACP_AGENT");
    }
    if (!custom.isEmpty()) {
        const QStringList parts = QProcess::splitCommand(custom);
        if (!parts.isEmpty()) {
            configs.append(
                AcpAgentConfig{QStringLiteral("custom"), QStringLiteral("Custom"), parts.first(), parts.mid(1), {}});
        }
    }
    return configs;
}

QString commitMessageModelLabel(const Settings& settings)
{
    if (settings.commitMessageModel.isEmpty()) {
        return {};
    }

    const QString agentName = agentDisplayName(settings.commitMessageAgent);
    QString provider = agentName;
    const int slash = settings.commitMessageModel.indexOf(QLatin1Char('/'));
    if (slash > 0) {
        provider = settings.commitMessageModel.left(slash);
    }

    QString model = settings.commitMessageModelName;
    if (model.isEmpty()) {
        model = settings.commitMessageModel.section(QLatin1Char('/'), -1);
    }

    if (provider.isEmpty() || provider == model) {
        return model;
    }
    return QStringLiteral("%1 · %2").arg(provider, model);
}

QString lowestThoughtLevelId(const QJsonArray& levels)
{
    // ACP option ids are ordered from lowest to highest; the name heuristic
    // covers agents that do not follow it.
    auto rank = [](const QString& id) {
        const QString lowered = id.toLower();
        if (lowered.contains(QStringLiteral("minimal"))) {
            return 0;
        }
        if (lowered.contains(QStringLiteral("low"))) {
            return 1;
        }
        if (lowered.contains(QStringLiteral("medium"))) {
            return 2;
        }
        if (lowered.contains(QStringLiteral("high"))) {
            return 3;
        }
        if (lowered.contains(QStringLiteral("max"))) {
            return 4;
        }
        return 2;
    };

    QString lowest;
    int lowestRank = 5;
    for (const QJsonValue& value : levels) {
        const QString id = value.toObject().value(QStringLiteral("levelId")).toString();
        if (id.isEmpty()) {
            continue;
        }
        const int current = rank(id);
        if (lowest.isEmpty() || current < lowestRank) {
            lowestRank = current;
            lowest = id;
        }
    }
    return lowest;
}

QString buildCommitMessagePrompt(const QString& instructions, const QString& context)
{
    QString prompt = instructions.trimmed();
    if (prompt.isEmpty()) {
        prompt = defaultCommitMessagePrompt();
    }

    QString trimmedContext = context;
    if (trimmedContext.size() > kMaxContextCharacters) {
        trimmedContext = trimmedContext.left(kMaxContextCharacters) + QStringLiteral("\n... (truncated)");
    }
    return prompt + QStringLiteral("\n\n") + trimmedContext;
}

QString cleanCommitMessage(const QString& text)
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

CommitMessageSettingsDialog::CommitMessageSettingsDialog(const QString& projectRoot, QWidget* parent)
    : QDialog(parent), m_projectRoot(projectRoot)
{
    setWindowTitle(tr("Commit Message Settings"));
    resize(560, 460);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    auto* form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(4);

    m_agentConfigs = commitMessageAgentConfigs();
    m_agents = ui::comboBox({}, this);
    m_agents->setObjectName(QStringLiteral("commitMessageSettingsAgent"));
    for (const AcpAgentConfig& agent : m_agentConfigs) {
        m_agents->addItem(agent.name, agent.id);
    }
    form->addRow(tr("Agent"), m_agents);

    m_models = ui::comboBox({}, this);
    m_models->setObjectName(QStringLiteral("commitMessageSettingsModel"));
    m_models->setEditable(true);
    m_models->lineEdit()->setPlaceholderText(tr("Select or type a model ID"));
    auto* modelRow = new QHBoxLayout;
    modelRow->setContentsMargins(0, 0, 0, 0);
    modelRow->setSpacing(4);
    modelRow->addWidget(m_models, 1);
    auto* refreshModels = ui::button(tr("Refresh"), ui::ButtonVariant::Ghost, this);
    refreshModels->setObjectName(QStringLiteral("commitMessageSettingsRefreshModels"));
    modelRow->addWidget(refreshModels);
    form->addRow(tr("Model"), modelRow);
    layout->addLayout(form);

    layout->addWidget(ui::label(tr("Prompt"), ui::LabelRole::Section, this));
    m_prompt = new QPlainTextEdit(this);
    m_prompt->setObjectName(QStringLiteral("commitMessageSettingsPrompt"));
    m_prompt->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_prompt->setMinimumHeight(120);
    const QString storedPrompt = SettingsService::instance().settings().commitMessagePrompt;
    m_prompt->setPlainText(storedPrompt.trimmed().isEmpty() ? defaultCommitMessagePrompt() : storedPrompt);
    layout->addWidget(m_prompt, 1);

    auto* promptHint =
        ui::label(tr("The selected diff is appended to this prompt automatically."), ui::LabelRole::Hint, this);
    promptHint->setWordWrap(true);
    layout->addWidget(promptHint);

    m_status = ui::label({}, ui::LabelRole::Hint, this);
    m_status->setObjectName(QStringLiteral("commitMessageSettingsStatus"));
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    m_buttons = ui::dialogButtons(this, QDialogButtonBox::Cancel);
    auto* saveButton = m_buttons->addButton(tr("Save"), QDialogButtonBox::AcceptRole);
    saveButton->setObjectName(QStringLiteral("commitMessageSettingsSave"));
    auto* resetButton = m_buttons->addButton(tr("Restore Default Prompt"), QDialogButtonBox::ResetRole);
    layout->addWidget(m_buttons);

    connect(m_agents, &QComboBox::currentIndexChanged, this, [this](int) { startAgent(); });
    connect(refreshModels, &QPushButton::clicked, this, &CommitMessageSettingsDialog::startAgent);
    connect(saveButton, &QPushButton::clicked, this, &CommitMessageSettingsDialog::save);
    connect(resetButton, &QPushButton::clicked, this, &CommitMessageSettingsDialog::restoreDefaultPrompt);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &CommitMessageSettingsDialog::reject);

    const int agentIndex = m_agents->findData(SettingsService::instance().settings().commitMessageAgent);
    if (agentIndex >= 0) {
        const QSignalBlocker blocker(m_agents);
        m_agents->setCurrentIndex(agentIndex);
    }

    startAgent();
}

CommitMessageSettingsDialog::~CommitMessageSettingsDialog() { stopAgent(); }

void CommitMessageSettingsDialog::startAgent()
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
    });
    connect(m_client, &AcpClient::stateChanged, this, [this, generation](const QString& state) {
        if (generation == m_generation && state == QStringLiteral("error")) {
            m_status->setText(tr("The agent stopped unexpectedly."));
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
        return;
    }

    m_status->setText(tr("Starting %1...").arg(config.name));
    m_models->clear();
}

void CommitMessageSettingsDialog::stopAgent()
{
    ++m_generation;
    if (m_client) {
        m_client->stop();
        m_client->deleteLater();
        m_client = nullptr;
    }
}

void CommitMessageSettingsDialog::updateModelList()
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

    const QString saved = SettingsService::instance().settings().commitMessageModel;
    if (!saved.isEmpty() && m_models->findData(saved) < 0) {
        m_models->addItem(saved, saved);
    }
    int current = m_models->findData(saved);
    if (current < 0) {
        current = m_models->findData(m_client->currentModelId());
    }
    if (current >= 0) {
        m_models->setCurrentIndex(current);
    }
    m_models->setEnabled(true);
    m_models->lineEdit()->setPlaceholderText(m_models->count() == 0 ? tr("No models reported; type a model ID")
                                                                    : tr("Select or type a model ID"));
}

void CommitMessageSettingsDialog::save()
{
    Settings settings = SettingsService::instance().settings();
    const int agentIndex = m_agents->currentIndex();
    if (agentIndex >= 0 && agentIndex < m_agentConfigs.size()) {
        settings.commitMessageAgent = m_agentConfigs.at(agentIndex).id;
    }
    const QString typed = m_models->currentText().trimmed();
    const QString selected = m_models->currentData().toString();
    if (!selected.isEmpty()) {
        settings.commitMessageModel = selected;
        settings.commitMessageModelName = typed;
    } else if (!typed.isEmpty()) {
        settings.commitMessageModel = typed;
        settings.commitMessageModelName = typed;
    }
    settings.commitMessagePrompt = m_prompt->toPlainText().trimmed();
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
    stopAgent();
    accept();
}

void CommitMessageSettingsDialog::restoreDefaultPrompt() { m_prompt->setPlainText(defaultCommitMessagePrompt()); }

void CommitMessageSettingsDialog::reject()
{
    stopAgent();
    QDialog::reject();
}

} // namespace loom
