// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QWidget>

class QListWidget;
class QToolButton;

namespace loom {

class NotificationsPanel : public QWidget
{
    Q_OBJECT

public:
    explicit NotificationsPanel(QWidget* parent = nullptr);

private:
    void rebuild();
    void activateSelected();

    QListWidget* m_list = nullptr;
    QToolButton* m_activateButton = nullptr;
};

} // namespace loom
