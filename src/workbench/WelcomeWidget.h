// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QStringList>
#include <QWidget>

class QLineEdit;
class QListWidget;

namespace loom {

class WelcomeWidget : public QWidget
{
    Q_OBJECT

public:
    explicit WelcomeWidget(const QStringList& recentProjects, QWidget* parent = nullptr);

signals:
    void openProjectRequested(const QString& path);
    void removeRecentProjectRequested(const QString& path);
    void openFolderRequested();
    void newFileRequested();

private:
    void rebuildRecentList(const QString& filter);
    void removeRecentProject(const QString& project);

    QStringList m_recentProjects;
    QLineEdit* m_search = nullptr;
    QListWidget* m_recent = nullptr;
};

} // namespace loom
