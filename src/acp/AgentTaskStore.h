// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "acp/AgentTask.h"

#include <QString>
#include <QVector>

namespace loom {

/// Stores agent tasks in a SQLite database shared by all projects.
///
/// Tasks live in the user's application data directory, not in the project
/// folder: they are private history rather than source files. Rows are keyed
/// by a project id derived from the canonical project path, and the full task
/// JSON is kept alongside indexed columns so the format can evolve.
///
/// Existing `<project>/.loom/agent/tasks/*.json` files are imported once.
class AgentTaskStore
{
public:
    /// `databasePath` is only needed by tests; by default the database is
    /// `agent-tasks.db` under QStandardPaths::AppDataLocation.
    explicit AgentTaskStore(QString projectRoot, QString databasePath = {});
    ~AgentTaskStore();

    AgentTaskStore(const AgentTaskStore&) = delete;
    AgentTaskStore& operator=(const AgentTaskStore&) = delete;

    QVector<AgentTask> loadAll() const;
    bool save(const AgentTask& task, QString* errorMessage = nullptr) const;
    bool remove(const QString& id) const;

    QString projectId() const;
    QString databasePath() const;

private:
    bool ensureOpen(QString* errorMessage) const;
    bool writeTask(const AgentTask& task, QString* errorMessage) const;
    void migrateLegacyTasks() const;

    QString m_projectRoot;
    QString m_projectId;
    QString m_databasePath;
    QString m_connectionName;
    mutable bool m_opened = false;
};

} // namespace loom
