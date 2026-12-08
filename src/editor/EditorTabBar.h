// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QTabBar>
#include <QTabWidget>

namespace loom {

class EditorTabBar : public QTabBar
{
    Q_OBJECT

public:
    explicit EditorTabBar(int tabHeight = 28, int barHeight = 38, QWidget* parent = nullptr);

    QSize tabSizeHint(int index) const override;
    QSize minimumTabSizeHint(int index) const override;

private:
    int m_tabHeight = 28;
};

/** QTabWidget with the compact IDE tab bar; used by the tool-window docks. */
class LoomTabWidget : public QTabWidget
{
    Q_OBJECT

public:
    explicit LoomTabWidget(QWidget* parent = nullptr);
};

} // namespace loom
