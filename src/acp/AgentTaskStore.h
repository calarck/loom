// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "acp/AgentTask.h"

#include <QString>
#include <QVector>

namespace loom {

class AgentTaskStore
{
public:
    explicit AgentTaskStore(QString directory);

    QVector<AgentTask> loadAll() const;
    bool save(const AgentTask& task, QString* errorMessage = nullptr) const;
    bool remove(const QString& id) const;
    QString directory() const;

private:
    QString pathFor(const QString& id) const;

    QString m_directory;
};

} // namespace loom
