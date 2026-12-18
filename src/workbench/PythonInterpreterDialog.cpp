// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/PythonInterpreterDialog.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QVBoxLayout>

using loom::PythonEnvironment;

namespace {

QString pythonExecutableIn(const QString& environmentRoot)
{
#ifdef Q_OS_WIN
    return QDir(environmentRoot).filePath(QStringLiteral("Scripts/python.exe"));
#else
    return QDir(environmentRoot).filePath(QStringLiteral("bin/python"));
#endif
}

QString environmentRootFor(const QString& pythonPath)
{
    QString root = QFileInfo(pythonPath).absolutePath();
    const QString leaf = QFileInfo(root).fileName();
    if (leaf.compare(QStringLiteral("bin"), Qt::CaseInsensitive) == 0 ||
        leaf.compare(QStringLiteral("Scripts"), Qt::CaseInsensitive) == 0) {
        root = QFileInfo(root).absolutePath();
    }
    return QDir::cleanPath(root);
}

QString environmentNameFor(const QString& pythonPath)
{
    const QString root = environmentRootFor(pythonPath);
    const QString name = QFileInfo(root).fileName();
    return name.isEmpty() ? pythonPath : name;
}

QString environmentKindFor(const QString& pythonPath)
{
    const QString root = environmentRootFor(pythonPath);
    if (QFileInfo::exists(QDir(root).filePath(QStringLiteral("conda-meta")))) {
        return QStringLiteral("conda");
    }

    if (QFileInfo::exists(QDir(root).filePath(QStringLiteral("pyvenv.cfg")))) {
        QFile config(QDir(root).filePath(QStringLiteral("pyvenv.cfg")));
        if (config.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString text = QString::fromUtf8(config.readAll());
            // uv marks the virtual environments it creates in pyvenv.cfg.
            static const QRegularExpression uvMarker(QStringLiteral(R"(^\s*uv\s*=)"),
                                                     QRegularExpression::MultilineOption);
            return uvMarker.match(text).hasMatch() ? QStringLiteral("uv") : QStringLiteral("venv");
        }
        return QStringLiteral("venv");
    }

    if (root.contains(QStringLiteral("/.pyenv/"))) {
        return QStringLiteral("pyenv");
    }
    if (root.contains(QStringLiteral("/.virtualenvs/"))) {
        return QStringLiteral("virtualenv");
    }

    const QString uvData = QDir::cleanPath(
        QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath(QStringLiteral("uv")));
    if (root.startsWith(uvData + QLatin1Char('/'))) {
        return QStringLiteral("uv");
    }
    return {};
}

void addEnvironment(QVector<PythonEnvironment>& environments, QSet<QString>& seen, const QString& name,
                    const QString& pythonPath)
{
    if (pythonPath.isEmpty()) {
        return;
    }

    const QFileInfo info(pythonPath);
    if (!info.exists() || !info.isFile() || !info.isExecutable()) {
        return;
    }

    // Keep symlinked interpreters (venv/bin/python) at their lexical path so
    // the environment root can still be identified from pyvenv.cfg/conda-meta.
    const QString absolute = QDir::cleanPath(info.absoluteFilePath());
    if (absolute.isEmpty() || seen.contains(absolute)) {
        return;
    }

    seen.insert(absolute);
    environments.append({name.isEmpty() ? environmentNameFor(absolute) : name, absolute, environmentKindFor(absolute)});
}

void addEnvironmentsInDirectory(QVector<PythonEnvironment>& environments, QSet<QString>& seen, const QString& directory)
{
    const QStringList entries = QDir(directory).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& entry : entries) {
        addEnvironment(environments, seen, entry, pythonExecutableIn(QDir(directory).filePath(entry)));
    }
}

} // namespace

namespace loom {

PythonInterpreterDialog::PythonInterpreterDialog(const QString& projectRoot, const QString& currentInterpreter,
                                                 QWidget* parent)
    : QDialog(parent), m_projectRoot(projectRoot), m_currentInterpreter(currentInterpreter)
{
    setWindowTitle(tr("Select Python Interpreter"));
    resize(720, 460);

    auto* layout = new QVBoxLayout(this);

    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(tr("Search Python environments..."));
    m_filter->setClearButtonEnabled(true);
    layout->addWidget(m_filter);

    m_list = new QListWidget(this);
    m_list->setAlternatingRowColors(true);
    layout->addWidget(m_list, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto* browse = buttons->addButton(tr("Browse..."), QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);

    m_environments = detectEnvironments(m_projectRoot);
    rebuildList();

    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString& text) { rebuildList(text); });
    connect(m_filter, &QLineEdit::returnPressed, this, [this] {
        if (m_list->count() > 0) {
            m_list->setCurrentRow(0);
            acceptCurrent();
        }
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this] { acceptCurrent(); });
    connect(buttons, &QDialogButtonBox::accepted, this, [this] { acceptCurrent(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Select Python Interpreter"), m_projectRoot);
        if (path.isEmpty()) {
            return;
        }
        m_selectedInterpreter = path;
        accept();
    });

    m_filter->setFocus();
}

QString PythonInterpreterDialog::selectedInterpreter() const { return m_selectedInterpreter; }

void PythonInterpreterDialog::rebuildList(const QString& filter)
{
    m_list->clear();

    const QString needle = filter.trimmed();
    const auto matches = [&needle](const QString& name, const QString& path) {
        return needle.isEmpty() || name.contains(needle, Qt::CaseInsensitive) ||
               path.contains(needle, Qt::CaseInsensitive);
    };

    if (matches(tr("Auto-detect"), {})) {
        auto* item = new QListWidgetItem(tr("Auto-detect (project default)"), m_list);
        item->setData(Qt::UserRole, QString());
        if (m_currentInterpreter.isEmpty()) {
            m_list->setCurrentItem(item);
        }
    }

    for (const PythonEnvironment& environment : m_environments) {
        if (!matches(environment.name, environment.path) && !matches(environment.kind, {})) {
            continue;
        }

        const QString prefix =
            environment.kind.isEmpty() || environment.name.startsWith(environment.kind, Qt::CaseInsensitive)
                ? QString()
                : QStringLiteral("[%1] ").arg(environment.kind);
        const QString label = prefix + environment.name + QStringLiteral("    ") + environment.path;
        auto* item = new QListWidgetItem(label, m_list);
        item->setToolTip(environment.path);
        item->setData(Qt::UserRole, environment.path);
        if (environment.path == m_currentInterpreter) {
            m_list->setCurrentItem(item);
        }
    }
}

void PythonInterpreterDialog::acceptCurrent()
{
    QListWidgetItem* item = m_list->currentItem();
    if (!item) {
        return;
    }
    m_selectedInterpreter = item->data(Qt::UserRole).toString();
    accept();
}

QVector<PythonEnvironment> PythonInterpreterDialog::detectEnvironments(const QString& projectRoot)
{
    QVector<PythonEnvironment> environments;
    QSet<QString> seen;

    // Project-local environments come first so they win on name clashes.
    if (!projectRoot.isEmpty()) {
        for (const QString& directory : {QStringLiteral(".venv"), QStringLiteral("venv"), QStringLiteral("env")}) {
            addEnvironment(environments, seen, directory, pythonExecutableIn(QDir(projectRoot).filePath(directory)));
        }
    }

    const QByteArray activeConda = qgetenv("CONDA_PREFIX");
    if (!activeConda.isEmpty()) {
        addEnvironment(environments, seen, QStringLiteral("conda (active)"),
                       pythonExecutableIn(QString::fromLocal8Bit(activeConda)));
    }

    const QByteArray activeVirtualEnv = qgetenv("VIRTUAL_ENV");
    if (!activeVirtualEnv.isEmpty()) {
        addEnvironment(environments, seen, QStringLiteral("venv (active)"),
                       pythonExecutableIn(QString::fromLocal8Bit(activeVirtualEnv)));
    }

    // Conda keeps a registry of every environment it has created.
    QFile condaEnvironments(QDir::home().filePath(QStringLiteral(".conda/environments.txt")));
    if (condaEnvironments.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!condaEnvironments.atEnd()) {
            const QString line = QString::fromLocal8Bit(condaEnvironments.readLine()).trimmed();
            if (!line.isEmpty() && !line.startsWith(QLatin1Char('#'))) {
                addEnvironment(environments, seen, {}, pythonExecutableIn(line));
            }
        }
    }

    for (const QString& distribution : {QStringLiteral("anaconda3"), QStringLiteral("miniconda3"),
                                        QStringLiteral("miniforge3"), QStringLiteral("mambaforge")}) {
        const QString root = QDir::home().filePath(distribution);
        addEnvironment(environments, seen, QStringLiteral("base"), pythonExecutableIn(root));
        addEnvironmentsInDirectory(environments, seen, QDir(root).filePath(QStringLiteral("envs")));
    }

    addEnvironmentsInDirectory(environments, seen, QDir::home().filePath(QStringLiteral(".pyenv/versions")));
    addEnvironmentsInDirectory(environments, seen, QDir::home().filePath(QStringLiteral(".virtualenvs")));

    const QString uvData =
        QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath(QStringLiteral("uv"));
    addEnvironmentsInDirectory(environments, seen, QDir(uvData).filePath(QStringLiteral("tools")));

    for (const QString& executable : {QStringLiteral("python3"), QStringLiteral("python")}) {
        const QString path = QStandardPaths::findExecutable(executable);
        addEnvironment(environments, seen, tr("System"), path);
    }

    for (const QString& path : {QStringLiteral("/usr/bin/python3"), QStringLiteral("/usr/local/bin/python3")}) {
        addEnvironment(environments, seen, tr("System"), path);
    }

    return environments;
}

} // namespace loom
