// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QList>
#include <QMenu>
#include <QStringList>

class QAction;
class QLineEdit;

namespace loom {

/// File > Recent Projects popup with a search field and per-project remove
/// buttons. Projects display their last path component and are filtered
/// case-insensitively by name or full path.
class RecentProjectsMenu : public QMenu
{
    Q_OBJECT

public:
    explicit RecentProjectsMenu(QWidget* parent = nullptr);

    void setProjects(const QStringList& projects);

signals:
    void openProjectRequested(const QString& path);
    void removeProjectRequested(const QString& path);

private:
    void rebuildList();

    QStringList m_projects;
    QStringList m_visibleProjects;
    QLineEdit* m_search = nullptr;
    QList<QAction*> m_projectActions;
};

} // namespace loom
