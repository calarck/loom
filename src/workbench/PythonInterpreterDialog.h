// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QDialog>
#include <QVector>

class QLineEdit;
class QListWidget;

namespace loom {

struct PythonEnvironment
{
    QString name;
    QString path;
    /// "conda", "venv", "uv", "pyenv", "virtualenv" or empty when unknown.
    QString kind;
};

// Searchable picker for the Python interpreter used by a project. An empty
// selection means "auto-detect" (project .venv/venv, then python3 on PATH).
class PythonInterpreterDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PythonInterpreterDialog(const QString& projectRoot, const QString& currentInterpreter,
                                     QWidget* parent = nullptr);

    QString selectedInterpreter() const;

    static QVector<PythonEnvironment> detectEnvironments(const QString& projectRoot);

private:
    void rebuildList(const QString& filter = {});
    void acceptCurrent();

    QString m_projectRoot;
    QString m_currentInterpreter;
    QString m_selectedInterpreter;
    QVector<PythonEnvironment> m_environments;
    QLineEdit* m_filter = nullptr;
    QListWidget* m_list = nullptr;
};

} // namespace loom
