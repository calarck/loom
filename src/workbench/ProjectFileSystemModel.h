// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vcs/GitService.h"

#include <QColor>
#include <QFileSystemModel>
#include <QHash>
#include <QSet>
#include <QString>

namespace loom {

/** Project tree model that supplies extension-aware document icons and Git
 *  status colours. */
class ProjectFileSystemModel : public QFileSystemModel
{
    Q_OBJECT

public:
    explicit ProjectFileSystemModel(QObject* parent = nullptr);

    /// Apply `git status` entries rooted at `repositoryRoot`. Files without a
    /// visible status (clean or ignored) keep the default text colour.
    void setGitStatus(const QString& repositoryRoot, const QVector<GitFileStatus>& files);
    void clearGitStatus();
    /// Drop cached theme colours and repaint decorated entries after a theme switch.
    void refreshTheme();

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

private:
    enum class GitState
    {
        Modified,
        Added,
        Deleted,
        Untracked,
        Conflict,
    };

    static QString normalizedPath(const QString& path);
    void notifyGitPathsChanged(const QSet<QString>& paths);
    QColor colorForGitState(GitState state) const;

    QHash<QString, GitState> m_gitStates;
    mutable QHash<int, QColor> m_gitColors;
    mutable int m_gitColorsVariant = -1;
    mutable bool m_gitColorsValid = false;
};

} // namespace loom
