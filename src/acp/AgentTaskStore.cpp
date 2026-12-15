// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AgentTaskStore.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>

namespace loom {

namespace {

constexpr int kBusyTimeoutMs = 5000;

QString canonicalProjectPath(const QString& projectRoot)
{
    const QString canonical = QFileInfo(projectRoot).canonicalFilePath();
    if (!canonical.isEmpty()) {
        return canonical;
    }
    if (projectRoot.isEmpty()) {
        return QDir::currentPath();
    }
    return QFileInfo(projectRoot).absoluteFilePath();
}

QString projectIdFor(const QString& projectRoot)
{
    return QString::fromLatin1(QCryptographicHash::hash(projectRoot.toUtf8(), QCryptographicHash::Sha1).toHex());
}

qint64 toMillis(const QDateTime& time) { return time.isValid() ? time.toMSecsSinceEpoch() : 0; }

} // namespace

AgentTaskStore::AgentTaskStore(QString projectRoot, QString databasePath)
    : m_projectRoot(canonicalProjectPath(projectRoot)), m_projectId(projectIdFor(m_projectRoot)),
      m_databasePath(std::move(databasePath)),
      m_connectionName(QStringLiteral("loom-agent-tasks-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)))
{
    if (m_databasePath.isEmpty()) {
        m_databasePath =
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/agent-tasks.db");
    }
}

AgentTaskStore::~AgentTaskStore()
{
    if (!QSqlDatabase::contains(m_connectionName)) {
        return;
    }
    {
        QSqlDatabase database = QSqlDatabase::database(m_connectionName, false);
        database.close();
    }
    QSqlDatabase::removeDatabase(m_connectionName);
}

QString AgentTaskStore::projectId() const { return m_projectId; }

QString AgentTaskStore::databasePath() const { return m_databasePath; }

bool AgentTaskStore::ensureOpen(QString* errorMessage) const
{
    if (m_opened) {
        return true;
    }

    const QString directory = QFileInfo(m_databasePath).absolutePath();
    if (!QDir().mkpath(directory)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Cannot create %1").arg(directory);
        }
        return false;
    }

    QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    database.setDatabaseName(m_databasePath);
    if (!database.open()) {
        if (errorMessage) {
            *errorMessage = database.lastError().text();
        }
        database = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
        return false;
    }

    const auto run = [&database, errorMessage](const QString& statement) {
        QSqlQuery query(database);
        if (query.exec(statement)) {
            return true;
        }
        if (errorMessage) {
            *errorMessage = query.lastError().text();
        }
        return false;
    };

    const QStringList schema{
        QStringLiteral("PRAGMA journal_mode=WAL"),
        QStringLiteral("PRAGMA busy_timeout=%1").arg(kBusyTimeoutMs),
        QStringLiteral("PRAGMA foreign_keys=ON"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS project ("
                       "id TEXT PRIMARY KEY, path TEXT NOT NULL, time_created INTEGER NOT NULL, "
                       "time_updated INTEGER NOT NULL)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS task ("
                       "id TEXT PRIMARY KEY, project_id TEXT NOT NULL REFERENCES project(id) ON DELETE CASCADE, "
                       "name TEXT NOT NULL DEFAULT '', agent_name TEXT NOT NULL DEFAULT '', "
                       "working_directory TEXT NOT NULL DEFAULT '', session_id TEXT NOT NULL DEFAULT '', "
                       "status TEXT NOT NULL DEFAULT '', data TEXT NOT NULL, "
                       "created_at INTEGER NOT NULL, updated_at INTEGER NOT NULL)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS task_project_updated_idx ON task(project_id, updated_at DESC)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS migration ("
                       "project_id TEXT NOT NULL, source TEXT NOT NULL, time_created INTEGER NOT NULL, "
                       "PRIMARY KEY (project_id, source))"),
    };
    for (const QString& statement : schema) {
        if (!run(statement)) {
            return false;
        }
    }

    QSqlQuery project(database);
    project.prepare(QStringLiteral("INSERT INTO project (id, path, time_created, time_updated) VALUES (?, ?, ?, ?) "
                                   "ON CONFLICT(id) DO UPDATE SET path = excluded.path, "
                                   "time_updated = excluded.time_updated"));
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    project.addBindValue(m_projectId);
    project.addBindValue(m_projectRoot);
    project.addBindValue(now);
    project.addBindValue(now);
    if (!project.exec()) {
        if (errorMessage) {
            *errorMessage = project.lastError().text();
        }
        return false;
    }

    m_opened = true;
    migrateLegacyTasks();
    return true;
}

void AgentTaskStore::migrateLegacyTasks() const
{
    const QString legacyDirectory = m_projectRoot + QStringLiteral("/.loom/agent/tasks");
    if (!QDir(legacyDirectory).exists()) {
        return;
    }

    QSqlDatabase database = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery check(database);
    check.prepare(QStringLiteral("SELECT 1 FROM migration WHERE project_id = ? AND source = ?"));
    check.addBindValue(m_projectId);
    check.addBindValue(QStringLiteral("legacy-json"));
    if (!check.exec() || check.next()) {
        return;
    }

    QDirIterator iterator(legacyDirectory, {QStringLiteral("*.json")}, QDir::Files);
    while (iterator.hasNext()) {
        QFile file(iterator.next());
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        if (!document.isObject()) {
            continue;
        }
        const AgentTask task = AgentTask::fromJson(document.object());
        if (!task.id.isEmpty()) {
            writeTask(task, nullptr);
        }
    }

    QSqlQuery mark(database);
    mark.prepare(QStringLiteral("INSERT OR IGNORE INTO migration (project_id, source, time_created) VALUES (?, ?, ?)"));
    mark.addBindValue(m_projectId);
    mark.addBindValue(QStringLiteral("legacy-json"));
    mark.addBindValue(QDateTime::currentMSecsSinceEpoch());
    mark.exec();
}

QVector<AgentTask> AgentTaskStore::loadAll() const
{
    QVector<AgentTask> tasks;
    if (!ensureOpen(nullptr)) {
        return tasks;
    }

    QSqlDatabase database = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT data FROM task WHERE project_id = ? ORDER BY updated_at DESC"));
    query.addBindValue(m_projectId);
    if (!query.exec()) {
        return tasks;
    }

    while (query.next()) {
        const QJsonDocument document = QJsonDocument::fromJson(query.value(0).toString().toUtf8());
        if (!document.isObject()) {
            continue;
        }
        AgentTask task = AgentTask::fromJson(document.object());
        if (!task.id.isEmpty()) {
            tasks.append(task);
        }
    }

    std::sort(tasks.begin(), tasks.end(),
              [](const AgentTask& left, const AgentTask& right) { return left.updatedAt > right.updatedAt; });
    return tasks;
}

bool AgentTaskStore::writeTask(const AgentTask& task, QString* errorMessage) const
{
    QSqlDatabase database = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery query(database);
    query.prepare(QStringLiteral(
        "INSERT INTO task (id, project_id, name, agent_name, working_directory, session_id, status, data, "
        "created_at, updated_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(id) DO UPDATE SET project_id = excluded.project_id, name = excluded.name, "
        "agent_name = excluded.agent_name, working_directory = excluded.working_directory, "
        "session_id = excluded.session_id, status = excluded.status, data = excluded.data, "
        "updated_at = excluded.updated_at"));
    query.addBindValue(task.id);
    query.addBindValue(m_projectId);
    query.addBindValue(task.name);
    query.addBindValue(task.agentName);
    query.addBindValue(task.workingDirectory);
    query.addBindValue(task.sessionId);
    query.addBindValue(task.status);
    query.addBindValue(QString::fromUtf8(QJsonDocument(task.toJson()).toJson(QJsonDocument::Compact)));
    query.addBindValue(toMillis(task.createdAt));
    query.addBindValue(toMillis(task.updatedAt));
    if (!query.exec()) {
        if (errorMessage) {
            *errorMessage = query.lastError().text();
        }
        return false;
    }
    return true;
}

bool AgentTaskStore::save(const AgentTask& task, QString* errorMessage) const
{
    static const QRegularExpression validId(QStringLiteral("^[A-Za-z0-9_-]+$"));
    if (!validId.match(task.id).hasMatch()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Invalid task id");
        }
        return false;
    }

    if (!ensureOpen(errorMessage)) {
        return false;
    }
    return writeTask(task, errorMessage);
}

bool AgentTaskStore::remove(const QString& id) const
{
    static const QRegularExpression validId(QStringLiteral("^[A-Za-z0-9_-]+$"));
    if (!validId.match(id).hasMatch()) {
        return false;
    }
    if (!ensureOpen(nullptr)) {
        return false;
    }

    QSqlDatabase database = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery query(database);
    query.prepare(QStringLiteral("DELETE FROM task WHERE id = ? AND project_id = ?"));
    query.addBindValue(id);
    query.addBindValue(m_projectId);
    if (!query.exec()) {
        return false;
    }
    return query.numRowsAffected() > 0;
}

} // namespace loom
