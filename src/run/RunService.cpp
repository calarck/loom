// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "run/RunService.h"

#include "core/NodeRuntime.h"
#include "settings/Settings.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

#ifndef Q_OS_WIN
#include <signal.h>
#include <unistd.h>
#endif

namespace {

QString resolveExecutable(const QString& program, const QStringList& pathEntries)
{
    if (program.isEmpty() || program.contains(QLatin1Char('/'))) {
        return program;
    }

#ifdef Q_OS_WIN
    const QStringList suffixes{QString(), QStringLiteral(".cmd"), QStringLiteral(".exe"), QStringLiteral(".bat")};
#else
    const QStringList suffixes{QString()};
#endif

    for (const QString& directory : pathEntries) {
        for (const QString& suffix : suffixes) {
            const QString candidate = QDir(directory).filePath(program + suffix);
            if (QFileInfo(candidate).isExecutable()) {
                return candidate;
            }
        }
    }
    return program;
}

#ifdef Q_OS_WIN
const QString kJavaExecutableName = QStringLiteral("java.exe");
#else
const QString kJavaExecutableName = QStringLiteral("java");
#endif

QString normalizedJavaHome(const QString& path)
{
    const QFileInfo info(path);
    if (info.isFile()) {
        const QDir bin = info.absoluteDir();
        return bin.dirName() == QStringLiteral("bin") ? QDir::cleanPath(bin.absoluteFilePath(QStringLiteral("..")))
                                                      : QString();
    }
    if (!info.isDir()) {
        return {};
    }

    const QDir directory(path);
    if (QFileInfo::exists(directory.filePath(QStringLiteral("bin/") + kJavaExecutableName))) {
        return QDir::cleanPath(directory.absolutePath());
    }
    // The user may have picked <jdk>/bin instead of the JDK home.
    if (QFileInfo::exists(directory.filePath(kJavaExecutableName))) {
        return QDir::cleanPath(directory.absoluteFilePath(QStringLiteral("..")));
    }
    return {};
}

QString packageManager(const QString& projectRoot)
{
    const QString configured = loom::SettingsService::instance().settings().projectPackageManagers.value(
        QFileInfo(projectRoot).canonicalFilePath());
    if (!configured.isEmpty()) {
        return configured;
    }

    if (QFileInfo::exists(projectRoot + QStringLiteral("/pnpm-lock.yaml"))) {
        return QStringLiteral("pnpm");
    }
    if (QFileInfo::exists(projectRoot + QStringLiteral("/yarn.lock"))) {
        return QStringLiteral("yarn");
    }
    if (QFileInfo::exists(projectRoot + QStringLiteral("/bun.lockb"))) {
        return QStringLiteral("bun");
    }
    return QStringLiteral("npm");
}

#ifndef Q_OS_WIN
bool processGroupExists(qint64 groupId) { return groupId > 0 && ::kill(static_cast<pid_t>(-groupId), 0) == 0; }
#endif

} // namespace

namespace loom {

QString stripAnsiSequences(const QString& text)
{
    QString result = text;

    static const QRegularExpression osc(QStringLiteral("\x1b\\].*?(?:\x07|\x1b\\\\)"),
                                        QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression csi(QStringLiteral("\x1b\\[[0-9;?]*[ -/]*[@-~]"));
    result.remove(osc);
    result.remove(csi);
    return result;
}

QString pythonInterpreterForProject(const QString& projectRoot)
{
    const QString configured =
        SettingsService::instance().settings().projectInterpreters.value(QFileInfo(projectRoot).canonicalFilePath());
    if (!configured.isEmpty() && QFileInfo(configured).isExecutable()) {
        return configured;
    }

    const QStringList candidates{
        projectRoot + QStringLiteral("/.venv/bin/python"),
        projectRoot + QStringLiteral("/venv/bin/python"),
    };
    for (const QString& candidate : candidates) {
        if (QFileInfo(candidate).isExecutable()) {
            return candidate;
        }
    }
    return QStandardPaths::findExecutable(QStringLiteral("python3"));
}

PythonEnvironmentInfo pythonEnvironmentForInterpreter(const QString& interpreter)
{
    PythonEnvironmentInfo result;
    if (interpreter.isEmpty()) {
        return result;
    }

    const QFileInfo info(interpreter);
    if (!info.exists() || !info.isFile()) {
        return result;
    }

    // Keep the lexical path: a virtual environment's bin/python is usually a
    // symlink to the base interpreter, and resolving it would lose the
    // environment root (pyvenv.cfg, conda-meta, ...).
    const QString absolute = QDir::cleanPath(info.absoluteFilePath());
    result.interpreter = absolute;
    const QFileInfo resolved(absolute);
    const QString executableDirectory = resolved.absolutePath();
    const QString executableDirectoryName = QFileInfo(executableDirectory).fileName();
    const bool inBinDirectory = executableDirectoryName.compare(QStringLiteral("bin"), Qt::CaseInsensitive) == 0 ||
                                executableDirectoryName.compare(QStringLiteral("Scripts"), Qt::CaseInsensitive) == 0;
    // Unix environments keep the interpreter in <env>/bin. Windows venvs use
    // <env>/Scripts, while conda installs python.exe directly in <env>.
    const QString root = inBinDirectory ? QFileInfo(executableDirectory).absolutePath() : executableDirectory;
    const QDir environmentDirectory(root);

    QString kind;
    if (QFileInfo(environmentDirectory.filePath(QStringLiteral("conda-meta"))).isDir()) {
        kind = QStringLiteral("conda");
    } else if (QFileInfo::exists(environmentDirectory.filePath(QStringLiteral("pyvenv.cfg")))) {
        kind = QStringLiteral("venv");
        QFile config(environmentDirectory.filePath(QStringLiteral("pyvenv.cfg")));
        if (config.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString text = QString::fromUtf8(config.readAll());
            static const QRegularExpression uvMarker(QStringLiteral(R"(^\s*uv\s*=)"),
                                                     QRegularExpression::MultilineOption);
            if (uvMarker.match(text).hasMatch()) {
                kind = QStringLiteral("uv");
            }
        }
    } else if (root.contains(QStringLiteral("/.pyenv/versions/"))) {
        kind = QStringLiteral("pyenv");
    } else if (root.contains(QStringLiteral("/.virtualenvs/"))) {
        kind = QStringLiteral("virtualenv");
    } else {
        const QString uvData = QDir::cleanPath(
            QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath(QStringLiteral("uv")));
        if (root.startsWith(uvData + QLatin1Char('/'))) {
            kind = QStringLiteral("uv");
        }
    }

    if (kind.isEmpty()) {
        return result;
    }

    result.root = QDir::cleanPath(root);
    result.binDirectory = QDir::cleanPath(executableDirectory);
    result.kind = kind;
    result.name = QFileInfo(result.root).fileName();
    if (result.name.isEmpty()) {
        result.name = result.root;
    }
    if (kind == QStringLiteral("conda")) {
        for (const QString& distribution : {QStringLiteral("anaconda3"), QStringLiteral("miniconda3"),
                                            QStringLiteral("miniforge3"), QStringLiteral("mambaforge")}) {
            if (result.root == QDir::cleanPath(QDir::home().filePath(distribution))) {
                result.name = QStringLiteral("base");
                break;
            }
        }
    } else if (kind == QStringLiteral("pyenv") && result.root.contains(QStringLiteral("/.pyenv/versions/"))) {
        result.name = result.root.section(QStringLiteral("/.pyenv/versions/"), 1).section(QLatin1Char('/'), 0, 0);
    }
    return result;
}

PythonEnvironmentInfo pythonEnvironmentForProject(const QString& projectRoot)
{
    if (projectRoot.isEmpty()) {
        return {};
    }
    return pythonEnvironmentForInterpreter(pythonInterpreterForProject(projectRoot));
}

QString nodeExecutableForProject(const QString& projectRoot)
{
    const QString configured = projectNodeExecutable(SettingsService::instance().settings(), projectRoot);
    if (!configured.isEmpty()) {
        return configured;
    }

    const QString fromPath = QStandardPaths::findExecutable(QStringLiteral("node"));
    if (!fromPath.isEmpty()) {
        return fromPath;
    }

    // GUI launches often lack the shell's nvm/fnm PATH, so fall back to the
    // Node installations found on disk.
    const QVector<NodeInstallation> installations = detectNodeInstallations(QDir::homePath());
    return installations.isEmpty() ? QString() : installations.first().executable;
}

QString javaHomeForProject(const QString& projectRoot)
{
    const QString configured =
        SettingsService::instance().settings().projectJdkPaths.value(QFileInfo(projectRoot).canonicalFilePath());
    const QString normalized = normalizedJavaHome(configured);
    if (!normalized.isEmpty()) {
        return normalized;
    }

    const QString fromEnvironment = normalizedJavaHome(qEnvironmentVariable("JAVA_HOME"));
    if (!fromEnvironment.isEmpty()) {
        return fromEnvironment;
    }

    const QString java = QStandardPaths::findExecutable(QStringLiteral("java"));
    if (!java.isEmpty()) {
        return QDir::cleanPath(QFileInfo(java).absoluteDir().absoluteFilePath(QStringLiteral("..")));
    }
    return {};
}

QString javaExecutableForProject(const QString& projectRoot)
{
    const QString home = javaHomeForProject(projectRoot);
    if (!home.isEmpty()) {
        const QString executable = QDir(home).filePath(QStringLiteral("bin/") + kJavaExecutableName);
        if (QFileInfo(executable).isExecutable()) {
            return executable;
        }
    }
    return QStandardPaths::findExecutable(QStringLiteral("java"));
}

QString mavenExecutableForProject(const QString& projectRoot)
{
    const QString configured = SettingsService::instance().settings().projectMavenExecutables.value(
        QFileInfo(projectRoot).canonicalFilePath());
    if (!configured.isEmpty() && QFileInfo(configured).isExecutable()) {
        return configured;
    }

#ifdef Q_OS_WIN
    const QString wrapper = QDir(projectRoot).filePath(QStringLiteral("mvnw.cmd"));
#else
    const QString wrapper = QDir(projectRoot).filePath(QStringLiteral("mvnw"));
#endif
    if (QFileInfo(wrapper).isExecutable()) {
        return wrapper;
    }

    QString maven = QStandardPaths::findExecutable(QStringLiteral("mvn.cmd"));
    if (maven.isEmpty()) {
        maven = QStandardPaths::findExecutable(QStringLiteral("mvn"));
    }
    return maven;
}

QString javaMainClassFromSource(const QString& source, const QString& fileName)
{
    static const QRegularExpression mainPattern(QStringLiteral(R"(\bstatic\s+void\s+main\s*\()"));
    if (!mainPattern.match(source).hasMatch()) {
        return {};
    }

    QString className = QFileInfo(fileName).completeBaseName();
    static const QRegularExpression typePattern(QStringLiteral(R"(\b(?:class|record|enum)\s+(\w+))"));
    if (!source.contains(QRegularExpression(
            QStringLiteral(R"(\b(?:class|record|enum)\s+%1\b)").arg(QRegularExpression::escape(className))))) {
        const QRegularExpressionMatch typeMatch = typePattern.match(source);
        if (typeMatch.hasMatch()) {
            className = typeMatch.captured(1);
        }
    }

    static const QRegularExpression packagePattern(QStringLiteral(R"(^\s*package\s+([\w.]+)\s*;)"),
                                                   QRegularExpression::MultilineOption);
    const QRegularExpressionMatch packageMatch = packagePattern.match(source);
    return packageMatch.hasMatch() ? packageMatch.captured(1) + QLatin1Char('.') + className : className;
}

QString javaMainClassForFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return javaMainClassFromSource(QString::fromUtf8(file.read(1024 * 1024)), path);
}

QString springBootMainClassForProject(const QString& projectRoot)
{
    const QString configured = SettingsService::instance().settings().projectSpringMainClasses.value(
        QFileInfo(projectRoot).canonicalFilePath());
    if (!configured.isEmpty()) {
        return configured;
    }

    const QString sources = QDir(projectRoot).filePath(QStringLiteral("src/main/java"));
    if (!QFileInfo(sources).isDir()) {
        return {};
    }

    QString fallback;
    QDirIterator it(sources, {QStringLiteral("*.java")}, QDir::Files, QDirIterator::Subdirectories);
    int scanned = 0;
    while (it.hasNext() && scanned < 4000) {
        const QString path = it.next();
        ++scanned;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QString source = QString::fromUtf8(file.read(512 * 1024));
        const QString mainClass = javaMainClassFromSource(source, path);
        if (mainClass.isEmpty()) {
            continue;
        }
        if (source.contains(QStringLiteral("@SpringBootApplication"))) {
            return mainClass;
        }
        if (fallback.isEmpty()) {
            fallback = mainClass;
        }
    }
    return fallback;
}

QVector<RunConfiguration> detectRunConfigurations(const QString& projectRoot)
{
    QVector<RunConfiguration> configurations;

    const QString packageJsonPath = projectRoot + QStringLiteral("/package.json");
    QFile packageJson(packageJsonPath);
    if (packageJson.open(QIODevice::ReadOnly)) {
        const QJsonObject object = QJsonDocument::fromJson(packageJson.readAll()).object();
        const QJsonObject scripts = object.value(QStringLiteral("scripts")).toObject();
        const QString manager = packageManager(projectRoot);
        for (auto it = scripts.begin(); it != scripts.end(); ++it) {
            RunConfiguration configuration;
            configuration.id = QStringLiteral("node:") + it.key();
            configuration.name = QStringLiteral("%1: %2").arg(manager, it.key());
            configuration.type = QStringLiteral("node");
            configuration.program = manager;
            configuration.arguments = {QStringLiteral("run"), it.key()};
            configuration.workingDirectory = projectRoot;
            configurations.append(configuration);
        }
    }

    const QString pomPath = QDir(projectRoot).filePath(QStringLiteral("pom.xml"));
    if (QFileInfo::exists(pomPath)) {
        QFile pom(pomPath);
        if (pom.open(QIODevice::ReadOnly)) {
            const QString pomText = QString::fromUtf8(pom.read(1024 * 1024));
            const QString maven = mavenExecutableForProject(projectRoot);
            if (!maven.isEmpty() && pomText.contains(QStringLiteral("spring-boot"))) {
                const QString mainClass = springBootMainClassForProject(projectRoot);
                RunConfiguration configuration;
                configuration.id =
                    QStringLiteral("springboot:") + (mainClass.isEmpty() ? QStringLiteral("app") : mainClass);
                configuration.name =
                    mainClass.isEmpty() ? QStringLiteral("Spring Boot") : QStringLiteral("Spring Boot: ") + mainClass;
                configuration.type = QStringLiteral("springboot");
                configuration.program = maven;
                configuration.arguments = {QStringLiteral("-q"), QStringLiteral("spring-boot:run")};
                if (!mainClass.isEmpty()) {
                    configuration.arguments.append(QStringLiteral("-Dspring-boot.run.main-class=") + mainClass);
                }
                configuration.workingDirectory = projectRoot;
                configurations.append(configuration);
            }
        }
    }

    const QString python = pythonInterpreterForProject(projectRoot);
    if (!python.isEmpty()) {
        if (QFileInfo::exists(projectRoot + QStringLiteral("/main.py"))) {
            configurations.append(RunConfiguration{QStringLiteral("python:main"),
                                                   QStringLiteral("Python: main.py"),
                                                   QStringLiteral("python"),
                                                   python,
                                                   {QStringLiteral("main.py")},
                                                   projectRoot});
        }
        if (QFileInfo::exists(projectRoot + QStringLiteral("/manage.py"))) {
            configurations.append(RunConfiguration{QStringLiteral("python:django"),
                                                   QStringLiteral("Django: runserver"),
                                                   QStringLiteral("python"),
                                                   python,
                                                   {QStringLiteral("manage.py"), QStringLiteral("runserver")},
                                                   projectRoot});
        }
        if (QFileInfo::exists(projectRoot + QStringLiteral("/pyproject.toml")) ||
            QFileInfo::exists(projectRoot + QStringLiteral("/pytest.ini"))) {
            configurations.append(RunConfiguration{QStringLiteral("python:pytest"),
                                                   QStringLiteral("pytest"),
                                                   QStringLiteral("python"),
                                                   python,
                                                   {QStringLiteral("-m"), QStringLiteral("pytest")},
                                                   projectRoot});
        }
    }

    return configurations;
}

RunService::RunService(QObject* parent) : QObject(parent), m_process(new QProcess(this))
{
    m_process->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        const QString text = stripAnsiSequences(QString::fromUtf8(m_process->readAllStandardOutput()));
        if (!text.isEmpty()) {
            emit outputReady(text);
        }
    });
    connect(m_process, &QProcess::started, this, [this] {
#ifndef Q_OS_WIN
        m_processGroupId = m_process->processId();
#endif
    });
    connect(m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus) {
        m_running = false;
#ifndef Q_OS_WIN
        // Keep tracking the group if children outlived the leader; stopping
        // still has to reach them. Clear it once the whole group is gone.
        if (!hasLiveProcessGroup()) {
            m_processGroupId = 0;
        }
#endif
        emit outputReady(QStringLiteral("\n[exit %1]\n").arg(exitCode));
        emit runFinished(exitCode);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            m_running = false;
            emit outputReady(QStringLiteral("[failed to start: %1]\n").arg(m_process->errorString()));
            emit runFinished(-1);
        }
    });
}

RunService::~RunService()
{
#ifdef Q_OS_WIN
    if (m_process->state() == QProcess::NotRunning) {
        return;
    }
#else
    if (m_process->state() == QProcess::NotRunning && !hasLiveProcessGroup()) {
        return;
    }
#endif

    terminateProcessTree(false);
    m_process->waitForFinished(500);
#ifdef Q_OS_WIN
    if (m_process->state() != QProcess::NotRunning) {
#else
    if (m_process->state() != QProcess::NotRunning || hasLiveProcessGroup()) {
#endif
        terminateProcessTree(true);
        m_process->waitForFinished(500);
    }
}

void RunService::run(const RunConfiguration& configuration)
{
    if (m_running) {
        emit outputReady(tr("\n[a process is already running]\n"));
        return;
    }

    ++m_runGeneration;
#ifndef Q_OS_WIN
    m_processGroupId = 0;
#endif
    m_running = true;
    m_process->setWorkingDirectory(configuration.workingDirectory);
#ifndef Q_OS_WIN
    // Run in a dedicated process group so stopping the configuration can
    // signal every process it spawned (npm -> sh -> node, ...).
    m_process->setChildProcessModifier([] { ::setpgid(0, 0); });
#endif

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    QStringList pathEntries =
        environment.value(QStringLiteral("PATH")).split(QDir::listSeparator(), Qt::SkipEmptyParts);
    const QString node = nodeExecutableForProject(configuration.workingDirectory);
    if (!node.isEmpty()) {
        pathEntries.prepend(nodeBinDirectory(node));
    }
    const QString javaHome = javaHomeForProject(configuration.workingDirectory);
    if (!javaHome.isEmpty()) {
        pathEntries.prepend(QDir(javaHome).filePath(QStringLiteral("bin")));
        environment.insert(QStringLiteral("JAVA_HOME"), javaHome);
    }
    environment.insert(QStringLiteral("PATH"), pathEntries.join(QDir::listSeparator()));
    m_process->setProcessEnvironment(environment);

    // Resolve tools such as pnpm/npm against the PATH we are about to give the
    // child, not the (often smaller) PATH of the GUI process.
    m_process->start(resolveExecutable(configuration.program, pathEntries), configuration.arguments);
    emit runStarted(configuration.name);
    emit outputReady(
        QStringLiteral("$ %1 %2\n").arg(configuration.program, configuration.arguments.join(QLatin1Char(' '))));
}

void RunService::stop()
{
#ifdef Q_OS_WIN
    if (m_process->state() == QProcess::NotRunning) {
        return;
    }
#else
    if (m_process->state() == QProcess::NotRunning && !hasLiveProcessGroup()) {
        return;
    }
#endif

#ifndef Q_OS_WIN
    qint64 groupId = m_processGroupId;
    const qint64 pid = m_process->processId();
    if (pid > 0) {
        groupId = pid;
    }
#endif
    const int generation = m_runGeneration;
    terminateProcessTree(false);
    QTimer::singleShot(1000, this,
                       [this, generation
#ifndef Q_OS_WIN
                        ,
                        groupId
#endif
    ] {
#ifndef Q_OS_WIN
                           if (generation != m_runGeneration) {
                               // A new run started while this stop was waiting to escalate;
                               // only force-kill the group captured for the old run.
                               if (processGroupExists(groupId)) {
                                   ::kill(static_cast<pid_t>(-groupId), SIGKILL);
                               }
                               return;
                           }
                           if (m_process->state() == QProcess::NotRunning && !processGroupExists(groupId)) {
                               m_processGroupId = 0;
                               return;
                           }
#endif
                           if (m_process->state() != QProcess::NotRunning
#ifndef Q_OS_WIN
                               || processGroupExists(groupId)
#endif
                           ) {
                               terminateProcessTree(true);
                           }
                       });
}

void RunService::terminateProcessTree(bool force)
{
    const qint64 pid = m_process->processId();
#ifdef Q_OS_WIN
    if (pid > 0) {
        QStringList arguments{QStringLiteral("/T"), QStringLiteral("/PID"), QString::number(pid)};
        if (force) {
            arguments.prepend(QStringLiteral("/F"));
        }
        QProcess::startDetached(QStringLiteral("taskkill"), arguments);
    }
    if (force) {
        m_process->kill();
    } else {
        m_process->terminate();
    }
#else
    // Signal the stored process group even after its leader has exited, so
    // servers spawned by npm/sh that ignore SIGTERM still get stopped.
    qint64 groupId = m_processGroupId;
    if (pid > 0) {
        groupId = pid;
    }
    if (groupId > 0 && ::kill(static_cast<pid_t>(-groupId), force ? SIGKILL : SIGTERM) == 0) {
        return;
    }
    // The child may not have reached setpgid() yet; fall back to signalling
    // just the child in that case.
    if (m_process->state() == QProcess::NotRunning) {
        return;
    }
    if (force) {
        m_process->kill();
    } else {
        m_process->terminate();
    }
#endif
}

#ifndef Q_OS_WIN
bool RunService::hasLiveProcessGroup() const { return processGroupExists(m_processGroupId); }
#endif

bool RunService::isRunning() const { return m_running; }

} // namespace loom
