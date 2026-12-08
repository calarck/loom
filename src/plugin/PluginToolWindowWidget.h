// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QWidget>

class QPlainTextEdit;

namespace loom {

class PluginManager;

class PluginToolWindowWidget : public QWidget
{
    Q_OBJECT

public:
    explicit PluginToolWindowWidget(PluginManager* manager, QString commandId, QWidget* parent = nullptr);

private:
    void refresh();

    PluginManager* m_manager = nullptr;
    QString m_commandId;
    QPlainTextEdit* m_output = nullptr;
};

} // namespace loom
