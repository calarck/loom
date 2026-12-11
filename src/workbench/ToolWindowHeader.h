// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QWidget>

class QLabel;
class QToolButton;

namespace loom {

class ToolWindowHeader : public QWidget
{
    Q_OBJECT

public:
    explicit ToolWindowHeader(const QString& id, const QString& title, QWidget* parent = nullptr);

    void setMaximized(bool maximized);
    void setMaximizeVisible(bool visible);
    void setHideVisible(bool visible);
    void addTrailingWidget(QWidget* widget);

signals:
    void hideRequested();
    void maximizeRequested();

private:
    QLabel* m_title = nullptr;
    QToolButton* m_maximizeButton = nullptr;
    QToolButton* m_hideButton = nullptr;
};

} // namespace loom
