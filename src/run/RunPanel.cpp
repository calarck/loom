// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "run/RunPanel.h"

#include "run/RunConfigurationDialog.h"
#include "settings/Settings.h"
#include "workbench/components/LinkTextEdit.h"
#include "workbench/components/Ui.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QProcess>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace loom {

namespace {

RunConfiguration storedToConfiguration(const StoredRunConfiguration& stored)
{
    RunConfiguration configuration;
    configuration.id = stored.id;
    configuration.name = stored.name;
    configuration.type = stored.type;
    configuration.program = stored.program;
    configuration.arguments = stored.arguments;
    configuration.workingDirectory = stored.workingDirectory;
    return configuration;
}

StoredRunConfiguration configurationToStored(const RunConfiguration& configuration)
{
    StoredRunConfiguration stored;
    stored.id = configuration.id;
    stored.name = configuration.name;
    stored.type = configuration.type;
    stored.program = configuration.program;
    stored.arguments = configuration.arguments;
    stored.workingDirectory = configuration.workingDirectory;
    return stored;
}

} // namespace

RunPanel::RunPanel(QWidget* parent) : QWidget(parent), m_service(new RunService(this))
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(4);

    m_configurations = ui::comboBox({}, this);
    m_configurations->setObjectName(QStringLiteral("runConfigurationSelector"));
    m_configurations->setContextMenuPolicy(Qt::CustomContextMenu);
    controls->addWidget(m_configurations, 1);

    m_packageManager = ui::comboBox({}, this);
    m_packageManager->setObjectName(QStringLiteral("runPackageManager"));
    m_packageManager->setToolTip(tr("Package manager used for Node script configurations"));
    m_packageManager->addItem(QStringLiteral("npm"), QStringLiteral("npm"));
    m_packageManager->addItem(QStringLiteral("pnpm"), QStringLiteral("pnpm"));
    m_packageManager->addItem(QStringLiteral("yarn"), QStringLiteral("yarn"));
    m_packageManager->addItem(QStringLiteral("bun"), QStringLiteral("bun"));
    m_packageManager->hide();
    controls->addWidget(m_packageManager);

    auto* runButton = new QToolButton(this);
    runButton->setText(tr("Run"));
    controls->addWidget(runButton);

    auto* stopButton = new QToolButton(this);
    stopButton->setText(tr("Stop"));
    controls->addWidget(stopButton);

    root->addLayout(controls);

    m_output = new LinkTextEdit(this);
    m_output->setObjectName(QStringLiteral("runOutput"));
    m_output->setMaximumBlockCount(5000);
    m_output->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_output->setContextMenuPolicy(Qt::CustomContextMenu);
    root->addWidget(m_output, 1);

    connect(m_output, &LinkTextEdit::linkActivated, this, &RunPanel::openLink);
    connect(m_output, &QWidget::customContextMenuRequested, this, [this](const QPoint& position) {
        QMenu* menu = m_output->createStandardContextMenu();
        menu->addSeparator();
        QAction* clearAction = menu->addAction(tr("Clear"));
        clearAction->setEnabled(!m_output->document()->isEmpty());
        connect(clearAction, &QAction::triggered, m_output, &QPlainTextEdit::clear);
        menu->exec(m_output->mapToGlobal(position));
        delete menu;
    });

    connect(runButton, &QToolButton::clicked, this, &RunPanel::runSelected);
    connect(stopButton, &QToolButton::clicked, this, &RunPanel::stop);
    connect(m_configurations, &QComboBox::currentIndexChanged, this, [this](int) {
        const QString id = currentConfigurationId();
        if (id == configureId()) {
            const int index = m_configurations->findData(m_lastConfigurationId);
            {
                const QSignalBlocker blocker(m_configurations);
                m_configurations->setCurrentIndex(index >= 0 ? index : 0);
            }
            editProjectConfiguration();
            return;
        }
        m_lastConfigurationId = id;
        emit currentConfigurationChanged(currentConfigurationLabel());
        updatePackageManagerControl();
        persistConfigurations();
    });
    connect(m_packageManager, &QComboBox::currentIndexChanged, this, [this](int) {
        if (m_projectRoot.isEmpty()) {
            return;
        }
        const QString manager = m_packageManager->currentData().toString();
        Settings settings = SettingsService::instance().settings();
        settings.projectPackageManagers.insert(QFileInfo(m_projectRoot).canonicalFilePath(), manager);
        SettingsService::instance().setSettings(settings);
        SettingsService::instance().save();

        const QString selected = currentConfigurationId();
        refreshConfigurations();
        selectConfiguration(selected);
    });
    connect(m_configurations, &QWidget::customContextMenuRequested, this, &RunPanel::showConfigurationMenu);
    connect(m_service, &RunService::outputReady, m_output, &QPlainTextEdit::appendPlainText);
    connect(m_service, &RunService::runStarted, this, [this](const QString& name) {
        m_output->appendPlainText(tr("=== %1 ===").arg(name));
        emit runningChanged(true);
    });
    connect(m_service, &RunService::runFinished, this, [this](int exitCode) {
        m_output->appendPlainText(tr("=== finished (%1) ===").arg(exitCode));
        emit runningChanged(false);
    });
}

void RunPanel::openLink(const QString& target)
{
    QString link = target.trimmed();
    while (!link.isEmpty() && QStringLiteral(".,;:").contains(link.back())) {
        link.chop(1);
    }
    if (link.isEmpty()) {
        return;
    }

    if (link.startsWith(QStringLiteral("http://")) || link.startsWith(QStringLiteral("https://"))) {
        QDesktopServices::openUrl(QUrl(link));
        return;
    }

    static const QRegularExpression hostPattern(QStringLiteral(R"(^(?:localhost|\d{1,3}(?:\.\d{1,3}){3}):\d+$)"));
    if (hostPattern.match(link).hasMatch()) {
        QDesktopServices::openUrl(QUrl(QStringLiteral("http://") + link));
        return;
    }

    static const QRegularExpression locationPattern(QStringLiteral(R"(^(.*?):(\d+)(?::(\d+))?$)"));
    QString path = link;
    int line = 1;
    int column = 1;
    const QRegularExpressionMatch match = locationPattern.match(link);
    if (match.hasMatch()) {
        path = match.captured(1);
        line = match.captured(2).toInt();
        column = match.captured(3).isEmpty() ? 1 : match.captured(3).toInt();
    }

    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).isRelative() && !m_projectRoot.isEmpty()) {
        path = QDir(m_projectRoot).filePath(path);
    }
    if (QFileInfo::exists(path)) {
        emit openLocationRequested(QFileInfo(path).absoluteFilePath(), line, column);
    }
}

void RunPanel::setProjectRoot(const QString& root)
{
    m_projectRoot = root;
    refreshConfigurations();
}

void RunPanel::setCurrentFile(const QString& path)
{
    if (m_currentFile == path) {
        return;
    }
    m_currentFile = path;
    rebuildConfigurationCombo();
}

QString RunPanel::currentFile() const { return m_currentFile; }

QString RunPanel::currentFileId() { return QStringLiteral("__current_file__"); }

QString RunPanel::configureId() { return QStringLiteral("__configure__"); }

void RunPanel::refreshConfigurations()
{
    m_configs = detectRunConfigurations(m_projectRoot);

    const Settings& settings = SettingsService::instance().settings();
    for (const StoredRunConfiguration& stored : settings.runConfigurations) {
        const QString directory = stored.workingDirectory;
        if (!m_projectRoot.isEmpty() && directory != m_projectRoot &&
            !directory.startsWith(m_projectRoot + QLatin1Char('/'))) {
            continue;
        }
        m_configs.append(storedToConfiguration(stored));
    }

    if (m_lastConfigurationId.isEmpty()) {
        m_lastConfigurationId = settings.lastRunConfigurationId;
    }
    rebuildConfigurationCombo();
}

void RunPanel::rebuildConfigurationCombo()
{
    {
        const QSignalBlocker blocker(m_configurations);
        m_configurations->clear();

        if (!m_currentFile.isEmpty()) {
            m_configurations->addItem(tr("Current File (%1)").arg(QFileInfo(m_currentFile).fileName()),
                                      currentFileId());
            m_configurations->setItemData(m_configurations->count() - 1, m_currentFile, Qt::ToolTipRole);
        }
        for (const RunConfiguration& configuration : m_configs) {
            const QString command =
                QStringLiteral("%1 %2").arg(configuration.program, configuration.arguments.join(QLatin1Char(' ')));
            m_configurations->addItem(configuration.name, configuration.id);
            m_configurations->setItemData(m_configurations->count() - 1, command, Qt::ToolTipRole);
        }
        m_configurations->addItem(tr("Edit Configurations…"), configureId());
        m_configurations->setEnabled(true);

        int index = m_configurations->findData(m_lastConfigurationId);
        if (index < 0) {
            index = 0;
        }
        m_configurations->setCurrentIndex(index);
        const QString selected = currentConfigurationId();
        m_lastConfigurationId = selected == configureId() ? QString() : selected;
    }
    updatePackageManagerControl();
    emit currentConfigurationChanged(m_lastConfigurationId.isEmpty() ? QString() : currentConfigurationLabel());
}

void RunPanel::updatePackageManagerControl()
{
    if (!m_packageManager) {
        return;
    }

    const QString id = currentConfigurationId();
    if (id == currentFileId() || id == configureId()) {
        m_packageManager->hide();
        return;
    }

    const RunConfiguration* current = nullptr;
    for (const RunConfiguration& configuration : m_configs) {
        if (configuration.id == id) {
            current = &configuration;
            break;
        }
    }

    const bool isNode = current && current->type == QStringLiteral("node");
    m_packageManager->setVisible(isNode);
    if (!isNode) {
        return;
    }

    QString manager = current->program;
    if (manager.contains(QLatin1Char('/'))) {
        manager = QFileInfo(manager).fileName();
    }
    const QSignalBlocker blocker(m_packageManager);
    const int index = m_packageManager->findData(manager);
    if (index >= 0) {
        m_packageManager->setCurrentIndex(index);
    }
}

void RunPanel::upsertConfiguration(const RunConfiguration& configuration)
{
    for (RunConfiguration& existing : m_configs) {
        if (existing.id == configuration.id) {
            existing = configuration;
            return;
        }
    }
    m_configs.append(configuration);
}

RunConfiguration RunPanel::fileConfiguration(const QString& path, QString* error) const
{
    const QFileInfo info(path);
    if (!info.exists()) {
        if (error) {
            *error = tr("[file not found: %1]").arg(path);
        }
        return {};
    }

    RunConfiguration configuration;
    configuration.id = QStringLiteral("file:") + info.absoluteFilePath();
    configuration.name = info.fileName();
    configuration.workingDirectory = info.absolutePath();
    configuration.type = QStringLiteral("file");

    const QString suffix = info.suffix().toLower();
    if (suffix == QStringLiteral("py")) {
        configuration.program = pythonInterpreterForProject(m_projectRoot);
        if (configuration.program.isEmpty()) {
            configuration.program = QStringLiteral("python3");
        }
        configuration.arguments = {info.fileName()};
    } else if (suffix == QStringLiteral("js") || suffix == QStringLiteral("mjs") || suffix == QStringLiteral("cjs")) {
        configuration.program = nodeExecutableForProject(m_projectRoot);
        if (configuration.program.isEmpty()) {
            configuration.program = QStringLiteral("node");
        }
        configuration.arguments = {info.fileName()};
    } else if (suffix == QStringLiteral("java")) {
        const QString mainClass = javaMainClassForFile(info.absoluteFilePath());
        if (mainClass.isEmpty()) {
            if (error) {
                *error = tr("[no main method in %1]").arg(info.fileName());
            }
            return {};
        }
        const bool mavenProject =
            !m_projectRoot.isEmpty() && QFileInfo::exists(QDir(m_projectRoot).filePath(QStringLiteral("pom.xml")));
        if (mavenProject) {
            configuration.program = mavenExecutableForProject(m_projectRoot);
            if (configuration.program.isEmpty()) {
                configuration.program = QStringLiteral("mvn");
            }
            configuration.arguments = {QStringLiteral("-q"), QStringLiteral("-DskipTests"), QStringLiteral("compile"),
                                       QStringLiteral("exec:java"), QStringLiteral("-Dexec.mainClass=") + mainClass};
            configuration.workingDirectory = m_projectRoot;
        } else {
            configuration.program = javaExecutableForProject(m_projectRoot);
            if (configuration.program.isEmpty()) {
                configuration.program = QStringLiteral("java");
            }
            configuration.arguments = {info.absoluteFilePath()};
        }
        configuration.type = QStringLiteral("java");
    } else {
        if (error) {
            *error = tr("[no runner for .%1 files]").arg(suffix);
        }
        return {};
    }
    return configuration;
}

void RunPanel::runFile(const QString& path)
{
    QString error;
    const RunConfiguration configuration = fileConfiguration(path, &error);
    if (!error.isEmpty()) {
        m_output->appendPlainText(error);
        return;
    }

    upsertConfiguration(configuration);
    m_lastConfigurationId = configuration.id;
    rebuildConfigurationCombo();
    runConfiguration(configuration);
}

void RunPanel::runSelected()
{
    const QString id = currentConfigurationId();
    if (id == currentFileId()) {
        runCurrentFile();
        return;
    }
    if (id == configureId()) {
        editProjectConfiguration();
        return;
    }
    for (const RunConfiguration& configuration : m_configs) {
        if (configuration.id == id) {
            runConfiguration(configuration);
            return;
        }
    }
}

void RunPanel::runCurrentFile()
{
    if (m_currentFile.isEmpty()) {
        m_output->appendPlainText(tr("[no file is open]"));
        return;
    }

    QString error;
    const RunConfiguration configuration = fileConfiguration(m_currentFile, &error);
    if (!error.isEmpty()) {
        m_output->appendPlainText(error);
        return;
    }

    m_lastConfigurationId = currentFileId();
    emit currentConfigurationChanged(currentConfigurationLabel());
    m_service->run(configuration);
}

void RunPanel::runConfiguration(const RunConfiguration& configuration)
{
    m_lastConfigurationId = configuration.id;
    persistConfigurations();
    emit currentConfigurationChanged(configuration.name);
    m_service->run(configuration);
}

void RunPanel::stop() { m_service->stop(); }

bool RunPanel::isRunning() const { return m_service->isRunning(); }

QString RunPanel::currentConfigurationId() const { return m_configurations->currentData().toString(); }

QString RunPanel::currentConfigurationLabel() const
{
    return m_configurations->currentIndex() >= 0 ? m_configurations->currentText() : QString();
}

const QVector<RunConfiguration>& RunPanel::configurations() const { return m_configs; }

void RunPanel::selectConfiguration(const QString& id)
{
    const int index = m_configurations->findData(id);
    if (index >= 0) {
        m_configurations->setCurrentIndex(index);
    }
}

void RunPanel::showConfigurationMenu(const QPoint& position)
{
    const bool hasConfiguration = !m_configs.isEmpty() && !currentConfigurationId().isEmpty();

    QMenu menu(this);
    QAction* runAction = menu.addAction(tr("Run"));
    QAction* editAction = menu.addAction(tr("Edit..."));
    QAction* deleteAction = menu.addAction(tr("Delete"));
    menu.addSeparator();
    QAction* configureAction = menu.addAction(tr("Edit Configurations…"));
    runAction->setEnabled(hasConfiguration);
    editAction->setEnabled(hasConfiguration);
    deleteAction->setEnabled(hasConfiguration);
    configureAction->setEnabled(!m_projectRoot.isEmpty());

    QAction* chosen = menu.exec(m_configurations->mapToGlobal(position));
    if (!chosen) {
        return;
    }
    if (chosen == runAction) {
        runSelected();
    } else if (chosen == editAction) {
        editSelectedConfiguration();
    } else if (chosen == deleteAction) {
        deleteSelectedConfiguration();
    } else if (chosen == configureAction) {
        editProjectConfiguration();
    }
}

void RunPanel::editSelectedConfiguration()
{
    const QString id = currentConfigurationId();
    if (id.isEmpty() || id == currentFileId() || id == configureId()) {
        return;
    }
    for (int i = 0; i < m_configs.size(); ++i) {
        if (m_configs.at(i).id != id) {
            continue;
        }
        RunConfiguration configuration = m_configs.at(i);
        if (!editConfigurationDialog(configuration)) {
            return;
        }
        m_configs[i] = configuration;
        m_lastConfigurationId = configuration.id;
        rebuildConfigurationCombo();
        persistConfigurations();
        return;
    }
}

void RunPanel::deleteSelectedConfiguration()
{
    const QString id = currentConfigurationId();
    if (id.isEmpty() || id == currentFileId() || id == configureId()) {
        return;
    }
    for (int i = 0; i < m_configs.size(); ++i) {
        if (m_configs.at(i).id == id) {
            m_configs.removeAt(i);
            break;
        }
    }
    if (m_lastConfigurationId == id) {
        m_lastConfigurationId.clear();
    }
    rebuildConfigurationCombo();
    persistConfigurations();
}

void RunPanel::editProjectConfiguration()
{
    if (m_projectRoot.isEmpty()) {
        return;
    }

    RunConfigurationDialog dialog(m_projectRoot, this);
    if (dialog.exec() == QDialog::Accepted) {
        refreshConfigurations();
    }
}

bool RunPanel::editConfigurationDialog(RunConfiguration& configuration)
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Edit Run Configuration"));

    auto* layout = new QFormLayout(&dialog);
    auto* name = new QLineEdit(configuration.name, &dialog);
    auto* program = new QLineEdit(configuration.program, &dialog);
    auto* arguments = new QLineEdit(configuration.arguments.join(QLatin1Char(' ')), &dialog);
    auto* directory = new QLineEdit(configuration.workingDirectory, &dialog);
    layout->addRow(tr("Name"), name);
    layout->addRow(tr("Program"), program);
    layout->addRow(tr("Arguments"), arguments);
    layout->addRow(tr("Working directory"), directory);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }

    const QString editedName = name->text().trimmed();
    if (!editedName.isEmpty()) {
        configuration.name = editedName;
    }
    configuration.program = program->text().trimmed();
    configuration.arguments = QProcess::splitCommand(arguments->text());
    configuration.workingDirectory = directory->text().trimmed();
    return true;
}

void RunPanel::persistConfigurations()
{
    Settings settings = SettingsService::instance().settings();

    QVector<StoredRunConfiguration> stored;
    // Keep the records of other projects, then rewrite this project's ones.
    for (const StoredRunConfiguration& existing : settings.runConfigurations) {
        const QString directory = existing.workingDirectory;
        const bool belongsToCurrentProject = m_projectRoot.isEmpty() || directory == m_projectRoot ||
                                             directory.startsWith(m_projectRoot + QLatin1Char('/'));
        if (!belongsToCurrentProject) {
            stored.append(existing);
        }
    }
    for (const RunConfiguration& configuration : m_configs) {
        // Project-detected configurations are regenerated, only keep records.
        if (configuration.type != QStringLiteral("file")) {
            continue;
        }
        stored.append(configurationToStored(configuration));
    }

    settings.runConfigurations = stored;
    settings.lastRunConfigurationId = m_lastConfigurationId;
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
}

} // namespace loom
