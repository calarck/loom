// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "run/RunService.h"

#include <QPoint>
#include <QWidget>

class QComboBox;
class QPlainTextEdit;

namespace loom {

class RunPanel : public QWidget
{
    Q_OBJECT

public:
    explicit RunPanel(QWidget* parent = nullptr);

    void setProjectRoot(const QString& root);
    void runSelected();
    void runFile(const QString& path);
    void stop();

    const QVector<RunConfiguration>& configurations() const;
    QString currentConfigurationId() const;
    void selectConfiguration(const QString& id);

signals:
    void currentConfigurationChanged(const QString& name);

private:
    void refreshConfigurations();
    void rebuildConfigurationCombo();
    void updatePackageManagerControl();
    void upsertConfiguration(const RunConfiguration& configuration);
    RunConfiguration fileConfiguration(const QString& path, QString* error) const;
    void runConfiguration(const RunConfiguration& configuration);
    void showConfigurationMenu(const QPoint& position);
    void editSelectedConfiguration();
    void deleteSelectedConfiguration();
    bool editConfigurationDialog(RunConfiguration& configuration);
    void persistConfigurations();

    RunService* m_service = nullptr;
    QComboBox* m_configurations = nullptr;
    QComboBox* m_packageManager = nullptr;
    QPlainTextEdit* m_output = nullptr;
    QVector<RunConfiguration> m_configs;
    QString m_projectRoot;
    QString m_lastConfigurationId;
};

} // namespace loom
