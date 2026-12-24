// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "run/RunConfigurationDialog.h"

#include "core/JavaRuntime.h"
#include "core/MavenRuntime.h"
#include "core/NodeRuntime.h"
#include "run/RunService.h"
#include "settings/Settings.h"
#include "workbench/PythonInterpreterDialog.h"
#include "workbench/components/Ui.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace loom {

RunConfigurationDialog::RunConfigurationDialog(const QString& projectRoot, QWidget* parent)
    : QDialog(parent), m_projectRoot(projectRoot)
{
    setObjectName(QStringLiteral("LoomDialog"));
    setWindowTitle(tr("Run Configuration"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    auto* content = new QHBoxLayout;
    content->setContentsMargins(0, 0, 0, 0);
    content->setSpacing(8);

    auto* languages = new QListWidget(this);
    languages->setObjectName(QStringLiteral("runConfigurationLanguages"));
    languages->setFixedWidth(140);
    languages->addItem(tr("Python"));
    languages->addItem(tr("Node.js"));
    languages->addItem(tr("Java"));
    languages->addItem(tr("Spring Boot"));
    content->addWidget(languages);

    auto* pages = new QStackedWidget(this);
    pages->addWidget(buildPythonPage());
    pages->addWidget(buildNodePage());
    pages->addWidget(buildJavaPage());
    pages->addWidget(buildSpringBootPage());
    content->addWidget(pages, 1);

    connect(languages, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
    languages->setCurrentRow(0);

    layout->addLayout(content, 1);
    layout->addWidget(ui::dialogButtons(this));
}

QWidget* RunConfigurationDialog::buildPythonPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    const QString projectKey = QFileInfo(m_projectRoot).canonicalFilePath();
    auto* row = new QWidget(page);
    auto* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(8);

    m_python = ui::lineEdit(tr("auto (.venv / venv / python3)"), row);
    m_python->setText(SettingsService::instance().settings().projectInterpreters.value(projectKey));
    rowLayout->addWidget(m_python, 1);

    auto* choose = ui::button(tr("Choose..."), ui::ButtonVariant::Secondary, row);
    rowLayout->addWidget(choose);

    auto* form = new QFormLayout;
    form->addRow(tr("Interpreter"), row);
    layout->addLayout(form);

    auto* hint = new QLabel(tr("Conda, venv and uv environments are detected automatically."), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    layout->addStretch(1);

    connect(choose, &QPushButton::clicked, this, &RunConfigurationDialog::choosePythonInterpreter);
    return page;
}

QWidget* RunConfigurationDialog::buildNodePage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    const QString projectKey = QFileInfo(m_projectRoot).canonicalFilePath();
    m_node = new QComboBox(page);
    m_node->addItem(tr("Auto (system Node.js)"), QString());
    for (const NodeInstallation& installation : detectNodeInstallations(QDir::homePath())) {
        m_node->addItem(installation.version, installation.executable);
        m_node->setItemData(m_node->count() - 1, installation.executable, Qt::ToolTipRole);
    }

    const QString configured = SettingsService::instance().settings().projectNodeVersions.value(projectKey);
    int index = m_node->findData(configured);
    if (!configured.isEmpty() && index < 0) {
        m_node->addItem(tr("%1 (configured)").arg(QFileInfo(configured).fileName()), configured);
        index = m_node->count() - 1;
    }
    m_node->setCurrentIndex(index < 0 ? 0 : index);

    m_packageManager = new QComboBox(page);
    m_packageManager->addItem(tr("Auto (from lockfile)"), QString());
    m_packageManager->addItem(QStringLiteral("npm"), QStringLiteral("npm"));
    m_packageManager->addItem(QStringLiteral("pnpm"), QStringLiteral("pnpm"));
    m_packageManager->addItem(QStringLiteral("yarn"), QStringLiteral("yarn"));
    m_packageManager->addItem(QStringLiteral("bun"), QStringLiteral("bun"));
    const QString configuredManager = SettingsService::instance().settings().projectPackageManagers.value(projectKey);
    const int managerIndex = m_packageManager->findData(configuredManager);
    m_packageManager->setCurrentIndex(managerIndex < 0 ? 0 : managerIndex);

    auto* form = new QFormLayout;
    form->addRow(tr("Node.js version"), m_node);
    form->addRow(tr("Package manager"), m_packageManager);
    layout->addLayout(form);

    auto* hint = new QLabel(tr("Used when running Node.js scripts and package.json scripts."), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    layout->addStretch(1);
    return page;
}

QWidget* RunConfigurationDialog::buildJavaPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    const QString projectKey = QFileInfo(m_projectRoot).canonicalFilePath();
    const QString configured = SettingsService::instance().settings().projectJdkPaths.value(projectKey);
    auto* row = new QWidget(page);
    auto* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(8);

    m_jdk = new QComboBox(row);
    m_jdk->addItem(tr("Auto (JAVA_HOME / java on PATH)"), QString());
    for (const JavaInstallation& installation : detectJavaInstallations(QDir::homePath())) {
        const QString label = installation.vendor.isEmpty()
                                  ? installation.version
                                  : tr("%1 (%2)").arg(installation.version, installation.vendor);
        m_jdk->addItem(label, installation.home);
        m_jdk->setItemData(m_jdk->count() - 1, installation.home, Qt::ToolTipRole);
    }
    int index = m_jdk->findData(configured);
    if (!configured.isEmpty() && index < 0) {
        m_jdk->addItem(tr("%1 (configured)").arg(QFileInfo(configured).fileName()), configured);
        m_jdk->setItemData(m_jdk->count() - 1, configured, Qt::ToolTipRole);
        index = m_jdk->count() - 1;
    }
    m_jdk->setCurrentIndex(index < 0 ? 0 : index);
    rowLayout->addWidget(m_jdk, 1);

    auto* browse = ui::button(tr("Browse..."), ui::ButtonVariant::Secondary, row);
    rowLayout->addWidget(browse);

    auto* form = new QFormLayout;
    form->addRow(tr("JDK home"), row);
    layout->addLayout(form);

    auto* hint = new QLabel(tr("Detected JDKs are listed automatically. The selected JDK's bin/java is used to "
                               "run Java programs and Maven builds."),
                            page);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    layout->addStretch(1);

    connect(browse, &QPushButton::clicked, this, &RunConfigurationDialog::chooseJdk);
    return page;
}

QWidget* RunConfigurationDialog::buildSpringBootPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    const Settings& settings = SettingsService::instance().settings();
    const QString projectKey = QFileInfo(m_projectRoot).canonicalFilePath();

    auto* mavenRow = new QWidget(page);
    auto* mavenLayout = new QHBoxLayout(mavenRow);
    mavenLayout->setContentsMargins(0, 0, 0, 0);
    mavenLayout->setSpacing(8);
    const QString configuredMaven = settings.projectMavenExecutables.value(projectKey);
    const QString normalizedConfiguredMaven = normalizedMavenExecutable(configuredMaven);
    const QString configuredMavenValue =
        normalizedConfiguredMaven.isEmpty() ? configuredMaven : normalizedConfiguredMaven;
    m_maven = new QComboBox(mavenRow);
    m_maven->addItem(tr("Auto (mvnw / mvn on PATH)"), QString());
    for (const MavenInstallation& installation : detectMavenInstallations(QDir::homePath())) {
        m_maven->addItem(installation.version, installation.executable);
        m_maven->setItemData(m_maven->count() - 1, installation.executable, Qt::ToolTipRole);
    }
    int mavenIndex = m_maven->findData(configuredMavenValue);
    if (!configuredMavenValue.isEmpty() && mavenIndex < 0) {
        m_maven->addItem(tr("%1 (configured)").arg(QFileInfo(configuredMavenValue).fileName()), configuredMavenValue);
        m_maven->setItemData(m_maven->count() - 1, configuredMavenValue, Qt::ToolTipRole);
        mavenIndex = m_maven->count() - 1;
    }
    m_maven->setCurrentIndex(mavenIndex < 0 ? 0 : mavenIndex);
    mavenLayout->addWidget(m_maven, 1);
    auto* browseMaven = ui::button(tr("Browse..."), ui::ButtonVariant::Secondary, mavenRow);
    mavenLayout->addWidget(browseMaven);

    auto* mainRow = new QWidget(page);
    auto* mainLayout = new QHBoxLayout(mainRow);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(8);
    m_mainClass = ui::lineEdit(tr("auto-detect from @SpringBootApplication"), mainRow);
    m_mainClass->setText(settings.projectSpringMainClasses.value(projectKey));
    mainLayout->addWidget(m_mainClass, 1);
    auto* detect = ui::button(tr("Detect"), ui::ButtonVariant::Secondary, mainRow);
    mainLayout->addWidget(detect);

    auto* form = new QFormLayout;
    form->addRow(tr("Maven"), mavenRow);
    form->addRow(tr("Main class"), mainRow);
    layout->addLayout(form);

    auto* hint = new QLabel(tr("Spring Boot projects run with mvn spring-boot:run."), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    layout->addStretch(1);

    connect(browseMaven, &QPushButton::clicked, this, &RunConfigurationDialog::chooseMaven);
    connect(detect, &QPushButton::clicked, this, &RunConfigurationDialog::detectMainClass);
    return page;
}

void RunConfigurationDialog::choosePythonInterpreter()
{
    PythonInterpreterDialog dialog(m_projectRoot, m_python->text().trimmed(), this);
    if (dialog.exec() == QDialog::Accepted) {
        m_python->setText(dialog.selectedInterpreter());
    }
}

void RunConfigurationDialog::chooseJdk()
{
    const QString directory =
        QFileDialog::getExistingDirectory(this, tr("Select JDK Home"), m_jdk->currentData().toString());
    if (directory.isEmpty()) {
        return;
    }

    const QString normalized = normalizedJavaHome(directory);
    const QString home = normalized.isEmpty() ? QDir::cleanPath(directory) : normalized;
    int index = m_jdk->findData(home);
    if (index < 0) {
        m_jdk->addItem(tr("%1 (selected)").arg(QFileInfo(home).fileName()), home);
        m_jdk->setItemData(m_jdk->count() - 1, home, Qt::ToolTipRole);
        index = m_jdk->count() - 1;
    }
    m_jdk->setCurrentIndex(index);
}

void RunConfigurationDialog::chooseMaven()
{
    const QString current = m_maven->currentData().toString();
    const QString start = current.isEmpty() ? QDir::homePath() : QFileInfo(current).absolutePath();
    const QString directory = QFileDialog::getExistingDirectory(this, tr("Select Maven Home"), start);
    if (directory.isEmpty()) {
        return;
    }

    const QString normalized = normalizedMavenExecutable(directory);
    const QString value = normalized.isEmpty() ? QDir::cleanPath(directory) : normalized;
    int index = m_maven->findData(value);
    if (index < 0) {
        const QString name =
            normalized.isEmpty() ? QFileInfo(value).fileName() : QFileInfo(QFileInfo(value).absolutePath()).fileName();
        m_maven->addItem(tr("%1 (selected)").arg(name), value);
        m_maven->setItemData(m_maven->count() - 1, value, Qt::ToolTipRole);
        index = m_maven->count() - 1;
    }
    m_maven->setCurrentIndex(index);
}

void RunConfigurationDialog::detectMainClass()
{
    const QString detected = springBootMainClassForProject(m_projectRoot);
    if (!detected.isEmpty()) {
        m_mainClass->setText(detected);
    }
}

void RunConfigurationDialog::accept()
{
    const QString projectKey = QFileInfo(m_projectRoot).canonicalFilePath();
    if (projectKey.isEmpty()) {
        QDialog::accept();
        return;
    }

    Settings settings = SettingsService::instance().settings();
    auto store = [&projectKey](QHash<QString, QString>& values, const QString& value) {
        const QString trimmed = value.trimmed();
        if (trimmed.isEmpty()) {
            values.remove(projectKey);
        } else {
            values.insert(projectKey, trimmed);
        }
    };

    if (m_python) {
        store(settings.projectInterpreters, m_python->text());
    }
    if (m_node) {
        store(settings.projectNodeVersions, m_node->currentData().toString());
    }
    if (m_packageManager) {
        store(settings.projectPackageManagers, m_packageManager->currentData().toString());
    }
    if (m_jdk) {
        store(settings.projectJdkPaths, m_jdk->currentData().toString());
    }
    if (m_maven) {
        store(settings.projectMavenExecutables, m_maven->currentData().toString());
    }
    if (m_mainClass) {
        store(settings.projectSpringMainClasses, m_mainClass->text());
    }

    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
    QDialog::accept();
}

} // namespace loom
