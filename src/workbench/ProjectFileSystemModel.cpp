// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/ProjectFileSystemModel.h"

#include "workbench/IconRegistry.h"
#include "workbench/Theme.h"

#include <QBrush>
#include <QDir>
#include <QFileInfo>
#include <QFont>

#include <optional>

namespace loom {

ProjectFileSystemModel::ProjectFileSystemModel(QObject* parent) : QFileSystemModel(parent) {}

void ProjectFileSystemModel::setGitStatus(const QString& repositoryRoot, const QVector<GitFileStatus>& files)
{
    const auto stateFor = [](const GitFileStatus& file) -> std::optional<GitState> {
        const QString kind = file.kind;
        if (kind == QLatin1String("Ignored")) {
            return std::nullopt;
        }
        if (kind == QLatin1String("Untracked")) {
            return GitState::Untracked;
        }
        if (kind == QLatin1String("Added")) {
            return GitState::Added;
        }
        if (kind == QLatin1String("Deleted")) {
            return GitState::Deleted;
        }
        if (kind == QLatin1String("Conflict")) {
            return GitState::Conflict;
        }
        if (kind == QLatin1String("Modified") || kind == QLatin1String("Renamed") || kind == QLatin1String("Changed")) {
            return GitState::Modified;
        }

        // Fall back to the porcelain status columns when the caller did not
        // provide a parsed kind.
        const auto is = [&file](char code) {
            return file.indexStatus == QLatin1Char(code) || file.worktreeStatus == QLatin1Char(code);
        };
        if (is('!')) {
            return std::nullopt;
        }
        if (is('?')) {
            return GitState::Untracked;
        }
        if (is('U')) {
            return GitState::Conflict;
        }
        if (is('D')) {
            return GitState::Deleted;
        }
        if (is('A')) {
            return GitState::Added;
        }
        if (is('M') || is('R') || is('C') || is('T')) {
            return GitState::Modified;
        }
        return std::nullopt;
    };

    QHash<QString, GitState> next;
    if (!repositoryRoot.isEmpty()) {
        const QDir repositoryDir(repositoryRoot);
        for (const GitFileStatus& file : files) {
            if (file.path.isEmpty()) {
                continue;
            }
            const std::optional<GitState> state = stateFor(file);
            if (!state) {
                continue;
            }
            const QString absolute =
                QDir::isAbsolutePath(file.path) ? file.path : repositoryDir.absoluteFilePath(file.path);
            next.insert(normalizedPath(absolute), *state);
        }
    }

    if (m_gitStates == next) {
        return;
    }

    QSet<QString> changed;
    changed.reserve(m_gitStates.size() + next.size());
    for (auto it = m_gitStates.cbegin(); it != m_gitStates.cend(); ++it) {
        changed.insert(it.key());
    }
    for (auto it = next.cbegin(); it != next.cend(); ++it) {
        changed.insert(it.key());
    }
    m_gitStates = std::move(next);
    notifyGitPathsChanged(changed);
}

void ProjectFileSystemModel::clearGitStatus() { setGitStatus(QString(), {}); }

void ProjectFileSystemModel::refreshTheme()
{
    m_gitColorsValid = false;
    QSet<QString> paths;
    paths.reserve(m_gitStates.size());
    for (auto it = m_gitStates.cbegin(); it != m_gitStates.cend(); ++it) {
        paths.insert(it.key());
    }
    notifyGitPathsChanged(paths);
}

QString ProjectFileSystemModel::normalizedPath(const QString& path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

void ProjectFileSystemModel::notifyGitPathsChanged(const QSet<QString>& paths)
{
    for (const QString& path : paths) {
        const QModelIndex changed = index(path, 0);
        if (changed.isValid()) {
            emit dataChanged(changed, changed, {Qt::ForegroundRole, Qt::FontRole});
        }
    }
}

QColor ProjectFileSystemModel::colorForGitState(GitState state) const
{
    const Theme::Variant variant = Theme::currentVariant();
    const int variantKey = static_cast<int>(variant);
    if (!m_gitColorsValid || m_gitColorsVariant != variantKey) {
        const ThemeTokens tokens = Theme::tokens(variant);
        m_gitColors.insert(static_cast<int>(GitState::Modified), tokens.vcsModified);
        m_gitColors.insert(static_cast<int>(GitState::Added), tokens.vcsAdded);
        m_gitColors.insert(static_cast<int>(GitState::Deleted), tokens.vcsDeleted);
        m_gitColors.insert(static_cast<int>(GitState::Untracked), tokens.vcsUntracked);
        m_gitColors.insert(static_cast<int>(GitState::Conflict), tokens.vcsConflict);
        m_gitColorsVariant = variantKey;
        m_gitColorsValid = true;
    }
    return m_gitColors.value(static_cast<int>(state));
}

QVariant ProjectFileSystemModel::data(const QModelIndex& index, int role) const
{
    if (index.isValid() && !isDir(index)) {
        const auto state = m_gitStates.constFind(normalizedPath(filePath(index)));
        if (state != m_gitStates.cend()) {
            if (role == Qt::ForegroundRole) {
                const QColor color = colorForGitState(*state);
                if (color.isValid()) {
                    return QBrush(color);
                }
            } else if (role == Qt::FontRole && *state == GitState::Deleted) {
                const QVariant base = QFileSystemModel::data(index, role);
                QFont font = base.isValid() ? base.value<QFont>() : QFont();
                font.setStrikeOut(true);
                return font;
            }
        }
    }

    if (role == Qt::DecorationRole && index.isValid()) {
        if (isDir(index)) {
            const QIcon icon = IconRegistry::instance().icon(QStringLiteral("folder"));
            if (!icon.isNull()) {
                return icon;
            }
        } else {
            const QIcon icon = IconRegistry::instance().fileIcon(filePath(index));
            if (!icon.isNull()) {
                return icon;
            }
        }
    }
    return QFileSystemModel::data(index, role);
}

} // namespace loom
