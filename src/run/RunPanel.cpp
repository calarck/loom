// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "run/RunPanel.h"

#include "workbench/components/Ui.h"

#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QToolButton>
#include <QVBoxLayout>

namespace loom {

RunPanel::RunPanel(QWidget* parent) : QWidget(parent), m_service(new RunService(this))
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(4);

    m_configurations = ui::comboBox({}, this);
    controls->addWidget(m_configurations, 1);

    auto* runButton = new QToolButton(this);
    runButton->setText(tr("Run"));
    controls->addWidget(runButton);

    auto* stopButton = new QToolButton(this);
    stopButton->setText(tr("Stop"));
    controls->addWidget(stopButton);

    root->addLayout(controls);

    m_output = new QPlainTextEdit(this);
    m_output->setReadOnly(true);
    m_output->setMaximumBlockCount(5000);
    m_output->setLineWrapMode(QPlainTextEdit::NoWrap);
    root->addWidget(m_output, 1);

    connect(runButton, &QToolButton::clicked, this, &RunPanel::runSelected);
    connect(stopButton, &QToolButton::clicked, this, &RunPanel::stop);
    connect(m_service, &RunService::outputReady, m_output, &QPlainTextEdit::appendPlainText);
    connect(m_service, &RunService::runStarted, this,
            [this](const QString& name) { m_output->appendPlainText(tr("=== %1 ===").arg(name)); });
    connect(m_service, &RunService::runFinished, this,
            [this](int exitCode) { m_output->appendPlainText(tr("=== finished (%1) ===").arg(exitCode)); });
}

void RunPanel::setProjectRoot(const QString& root)
{
    m_projectRoot = root;
    refreshConfigurations();
}

void RunPanel::refreshConfigurations()
{
    m_configs = detectRunConfigurations(m_projectRoot);
    m_configurations->clear();

    if (m_configs.isEmpty()) {
        m_configurations->addItem(tr("No run configurations"));
        m_configurations->setEnabled(false);
        return;
    }

    m_configurations->setEnabled(true);
    for (const RunConfiguration& configuration : m_configs) {
        m_configurations->addItem(configuration.name);
    }
}

void RunPanel::runSelected()
{
    const int index = m_configurations->currentIndex();
    if (index < 0 || index >= m_configs.size()) {
        return;
    }
    m_service->run(m_configs.at(index));
}

void RunPanel::runFile(const QString& path)
{
    const QFileInfo info(path);
    if (!info.exists()) {
        return;
    }

    RunConfiguration configuration;
    configuration.name = info.fileName();
    configuration.workingDirectory = info.absolutePath();
    configuration.type = QStringLiteral("file");

    const QString suffix = info.suffix().toLower();
    if (suffix == QStringLiteral("py")) {
        configuration.program = QStringLiteral("python3");
        configuration.arguments = {info.fileName()};
    } else if (suffix == QStringLiteral("js") || suffix == QStringLiteral("mjs") || suffix == QStringLiteral("cjs")) {
        configuration.program = QStringLiteral("node");
        configuration.arguments = {info.fileName()};
    } else {
        m_output->appendPlainText(tr("[no runner for .%1 files]").arg(suffix));
        return;
    }

    m_service->run(configuration);
}

void RunPanel::stop() { m_service->stop(); }

} // namespace loom
