// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "run/RunService.h"

#include <QPoint>
#include <QWidget>

class QComboBox;

namespace loom {

class LinkTextEdit;

class RunPanel : public QWidget
{
    Q_OBJECT

public:
    explicit RunPanel(QWidget* parent = nullptr);

    void setProjectRoot(const QString& root);
    void setCurrentFile(const QString& path);
    QString currentFile() const;
    void runSelected();
    void runFile(const QString& path);
    void stop();
    bool isRunning() const;

    const QVector<RunConfiguration>& configurations() const;
    QString currentConfigurationId() const;
    void selectConfiguration(const QString& id);

    /// Pseudo entries that always bracket the configuration list.
    static QString currentFileId();
    static QString configureId();

signals:
    void currentConfigurationChanged(const QString& name);
    /// Emitted when a run process starts or stops.
    void runningChanged(bool running);
    /// A file location printed in the output was activated.
    void openLocationRequested(const QString& path, int line, int column);

private:
    void refreshConfigurations();
    void rebuildConfigurationCombo();
    void updatePackageManagerControl();
    void upsertConfiguration(const RunConfiguration& configuration);
    RunConfiguration fileConfiguration(const QString& path, QString* error) const;
    void runConfiguration(const RunConfiguration& configuration);
    void runCurrentFile();
    void showConfigurationMenu(const QPoint& position);
    void editSelectedConfiguration();
    void deleteSelectedConfiguration();
    void editProjectConfiguration();
    bool editConfigurationDialog(RunConfiguration& configuration);
    void persistConfigurations();
    void openLink(const QString& target);
    QString currentConfigurationLabel() const;

    RunService* m_service = nullptr;
    QComboBox* m_configurations = nullptr;
    QComboBox* m_packageManager = nullptr;
    LinkTextEdit* m_output = nullptr;
    QVector<RunConfiguration> m_configs;
    QString m_projectRoot;
    QString m_currentFile;
    QString m_lastConfigurationId;
};

} // namespace loom
