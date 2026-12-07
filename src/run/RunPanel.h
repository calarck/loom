// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "run/RunService.h"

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

private:
    void refreshConfigurations();

    RunService* m_service = nullptr;
    QComboBox* m_configurations = nullptr;
    QPlainTextEdit* m_output = nullptr;
    QVector<RunConfiguration> m_configs;
    QString m_projectRoot;
};

} // namespace loom
