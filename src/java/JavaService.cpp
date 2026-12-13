// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "java/JavaService.h"

#include "java/ClassFile.h"
#include "java/JavaNavigator.h"
#include "java/JavaProject.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

#include <QtConcurrent>

namespace loom::java {
namespace {

bool writeTextFile(const QString& path, const QString& text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(text.toUtf8());
    return true;
}

} // namespace

JavaService::JavaService(QObject* parent) : QObject(parent) {}

JavaService::~JavaService()
{
    for (QFutureWatcher<IndexResult>* watcher : m_watchers) {
        watcher->waitForFinished();
    }
    m_watchers.clear();
    if (m_referenceWatcher) {
        m_referenceWatcher->waitForFinished();
    }
    if (m_navigationWatcher) {
        m_navigationWatcher->waitForFinished();
    }
}

void JavaService::setProjectRoot(const QString& root)
{
    const QString normalized = root.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(root).absoluteFilePath());
    if (normalized == m_projectRoot) {
        return;
    }
    m_projectRoot = normalized;
    m_index.reset();
    const quint64 generation = ++m_generation;

    if (normalized.isEmpty()) {
        emit statusChanged(tr("Java: no project"));
        return;
    }

    // Each run gets its own watcher so a superseded index build can finish
    // without touching the service state. The destructor waits for all of
    // them, which keeps the captured "this" valid.
    auto* watcher = new QFutureWatcher<IndexResult>(this);
    m_watchers.append(watcher);
    connect(watcher, &QFutureWatcher<IndexResult>::finished, this, [this, watcher, generation] {
        m_watchers.removeAll(watcher);
        if (generation == m_generation) {
            const IndexResult result = watcher->result();
            m_index = result.index;
            emit statusChanged(result.status);
            if (m_index) {
                emit indexReady(m_index->typeCount());
            }
        }
        watcher->deleteLater();
    });

    emit statusChanged(tr("Java: indexing..."));
    watcher->setFuture(QtConcurrent::run(&JavaService::buildIndex, this, normalized));
}

QString JavaService::projectRoot() const { return m_projectRoot; }

bool JavaService::isIndexReady() const { return m_index != nullptr; }

Location JavaService::findDefinition(const QString& path, const QString& text, int line, int character)
{
    if (!m_index) {
        return {};
    }
    JavaNavigator navigator(m_index.get());
    return navigator.findDefinition(path, text, line, character);
}

QVector<Location> JavaService::findImplementations(const QString& path, const QString& text, int line, int character)
{
    if (!m_index) {
        return {};
    }
    JavaNavigator navigator(m_index.get());
    return navigator.findImplementations(path, text, line, character);
}

QVector<Location> JavaService::findSpringBeans(const QString& path, const QString& text, int line, int character)
{
    if (!m_index) {
        return {};
    }
    JavaNavigator navigator(m_index.get());
    return navigator.findSpringBeans(path, text, line, character);
}

void JavaService::requestReferences(const QString& path, const QString& text, int line, int character)
{
    if (!m_index) {
        emit referencesFound(path, {});
        return;
    }

    if (!m_referenceWatcher) {
        m_referenceWatcher = new QFutureWatcher<ReferenceResult>(this);
        connect(m_referenceWatcher, &QFutureWatcher<ReferenceResult>::finished, this, [this] {
            const ReferenceResult result = m_referenceWatcher->result();
            emit referencesFound(result.path, result.locations);
        });
    }

    const std::shared_ptr<JavaIndex> index = m_index;
    m_referenceWatcher->setFuture(QtConcurrent::run([index, path, text, line, character] {
        JavaNavigator navigator(index.get());
        return ReferenceResult{path, navigator.findReferences(path, text, line, character)};
    }));
}

void JavaService::requestNavigationTargets(const QString& path, const QString& text, int line, int character)
{
    if (!m_index) {
        emit navigationTargetsReady(path, {});
        return;
    }

    if (!m_navigationWatcher) {
        m_navigationWatcher = new QFutureWatcher<NavigationResult>(this);
        connect(m_navigationWatcher, &QFutureWatcher<NavigationResult>::finished, this, [this] {
            const NavigationResult result = m_navigationWatcher->result();
            emit navigationTargetsReady(result.path, result.locations);
        });
    }

    const std::shared_ptr<JavaIndex> index = m_index;
    m_navigationWatcher->setFuture(QtConcurrent::run([index, path, text, line, character] {
        JavaNavigator navigator(index.get());
        return NavigationResult{path, navigator.findNavigationTargets(path, text, line, character)};
    }));
}

void JavaService::decompile(const Location& location, const QString& targetPath)
{
    if (!m_index || location.path.isEmpty() || location.entry.isEmpty()) {
        emit decompiled(targetPath, false, tr("Nothing to decompile"));
        return;
    }

    const QByteArray bytes = m_index->readArchiveEntry(location.path, location.entry);
    if (bytes.isEmpty()) {
        emit decompiled(targetPath, false, tr("Cannot read %1").arg(location.entry));
        return;
    }

    const QString classDirectory =
        QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).filePath(QStringLiteral("java/classes"));
    QDir().mkpath(classDirectory);
    const QByteArray key =
        QCryptographicHash::hash((location.path + QLatin1Char('!') + location.entry).toUtf8(), QCryptographicHash::Sha1)
            .toHex();
    const QString classFile = QDir(classDirectory).filePath(QString::fromUtf8(key) + QStringLiteral(".class"));
    QFile classOutput(classFile);
    if (!classOutput.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit decompiled(targetPath, false, tr("Cannot write %1").arg(classFile));
        return;
    }
    classOutput.write(bytes);
    classOutput.close();

    const QString cfr = ensureCfrArchive();
    const QString java = QStandardPaths::findExecutable(QStringLiteral("java"));
    if (cfr.isEmpty() || java.isEmpty()) {
        writeTextFile(targetPath, classOutline(location));
        emit decompiled(targetPath, false, tr("Decompiler unavailable; showing class outline"));
        return;
    }

    auto* process = new QProcess(this);
    process->setProgram(java);
    process->setArguments({QStringLiteral("-Xmx256m"), QStringLiteral("-jar"), cfr, classFile});
    connect(process, &QProcess::finished, this,
            [this, process, targetPath, location](int exitCode, QProcess::ExitStatus status) {
                const QString output = QString::fromUtf8(process->readAllStandardOutput());
                const QString errorOutput = QString::fromUtf8(process->readAllStandardError()).trimmed();
                process->deleteLater();
                if (status == QProcess::NormalExit && exitCode == 0 && !output.trimmed().isEmpty()) {
                    writeTextFile(targetPath, output);
                    emit decompiled(targetPath, true, {});
                } else {
                    writeTextFile(targetPath, classOutline(location));
                    emit decompiled(targetPath, false,
                                    errorOutput.isEmpty() ? tr("Decompilation failed") : errorOutput);
                }
            });
    connect(process, &QProcess::errorOccurred, this,
            [this, process, targetPath, location](QProcess::ProcessError error) {
                if (error != QProcess::FailedToStart) {
                    return;
                }
                process->deleteLater();
                writeTextFile(targetPath, classOutline(location));
                emit decompiled(targetPath, false, tr("Cannot start the decompiler"));
            });
    QTimer::singleShot(30000, process, [process] {
        if (process->state() != QProcess::NotRunning) {
            process->kill();
        }
    });
    process->start();
}

QString JavaService::readSource(const Location& location, QString* error) const
{
    if (!location.isArchiveEntry()) {
        QFile file(location.path);
        if (!file.open(QIODevice::ReadOnly)) {
            if (error) {
                *error = tr("Cannot open %1").arg(location.path);
            }
            return {};
        }
        return QString::fromUtf8(file.readAll());
    }
    if (!m_index) {
        if (error) {
            *error = tr("Java index is not ready");
        }
        return {};
    }
    return QString::fromUtf8(m_index->readArchiveEntry(location.path, location.entry, error));
}

JavaService::IndexResult JavaService::buildIndex(const QString& root) const
{
    IndexResult result;
    const auto project = discoverJavaProject(root);
    if (!project) {
        result.status = tr("Java: no project at %1").arg(root);
        return result;
    }

    auto index = std::make_shared<JavaIndex>();
    QStringList jars = project->classpathJars;
    if (project->buildTool == QStringLiteral("maven") && !project->projectFile.isEmpty()) {
        jars += classpathFromMaven(project->rootPath, project->projectFile);
    }

    for (const QString& sourceRoot : project->sourceRoots) {
        index->addSourceRoot(sourceRoot);
    }
    for (const QString& jar : jars) {
        index->addArchive(jar);
    }
    for (const QString& sourceArchive : project->jdkSourceArchives) {
        index->addSourceArchive(sourceArchive);
    }
    index->finalize();

    result.index = index;
    result.status = tr("Java: %1 types indexed").arg(index->typeCount());
    return result;
}

QString JavaService::classpathFile(const QString& root)
{
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QString directory = QDir(cache).filePath(QStringLiteral("java"));
    QDir().mkpath(directory);
    const QByteArray key = QCryptographicHash::hash(root.toUtf8(), QCryptographicHash::Sha1).toHex();
    return QDir(directory).filePath(QString::fromUtf8(key) + QStringLiteral("-classpath.txt"));
}

QStringList JavaService::classpathFromMaven(const QString& root, const QString& pomPath)
{
    QString maven = QStandardPaths::findExecutable(QStringLiteral("mvn.cmd"));
    if (maven.isEmpty()) {
        maven = QStandardPaths::findExecutable(QStringLiteral("mvn"));
    }
    if (maven.isEmpty()) {
        return {};
    }

    const QString outputFile = classpathFile(root);
    QFile::remove(outputFile);

    QProcess process;
#ifdef Q_OS_WIN
    process.setProgram(QStringLiteral("cmd.exe"));
    process.setArguments(QStringList{QStringLiteral("/c"), maven} + mavenClasspathArguments(pomPath, outputFile));
#else
    process.setProgram(maven);
    process.setArguments(mavenClasspathArguments(pomPath, outputFile));
#endif
    process.setWorkingDirectory(root);
    process.start();
    if (!process.waitForFinished(180000)) {
        process.kill();
        process.waitForFinished(5000);
        return {};
    }

    QFile file(outputFile);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QString classpath = QString::fromUtf8(file.readAll()).trimmed();
    if (classpath.isEmpty()) {
        return {};
    }
    return classpath.split(QDir::listSeparator(), Qt::SkipEmptyParts);
}

QString JavaService::ensureCfrArchive()
{
    const QString directory =
        QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).filePath(QStringLiteral("java"));
    QDir().mkpath(directory);
    const QString target = QDir(directory).filePath(QStringLiteral("cfr.jar"));
    if (QFileInfo(target).size() > 0) {
        return target;
    }
    if (!QFile::copy(QStringLiteral(":/java/cfr.jar"), target)) {
        return QFileInfo(target).isFile() ? target : QString();
    }
    return target;
}

QString JavaService::classOutline(const Location& location) const
{
    QString text = QStringLiteral("// Source not available.\n// Class outline for %1\n\n")
                       .arg(location.label.isEmpty() ? location.entry : location.label);
    if (!m_index) {
        return text;
    }
    const auto parsed = parseClassFile(m_index->readArchiveEntry(location.path, location.entry));
    if (!parsed) {
        return text;
    }

    const QString name = parsed->dottedName();
    const QString package = name.section(QLatin1Char('.'), 0, -2);
    const QString simple = name.section(QLatin1Char('.'), -1);
    if (!package.isEmpty()) {
        text += QStringLiteral("package %1;\n\n").arg(package);
    }
    text += parsed->isInterface() ? QStringLiteral("public interface ") : QStringLiteral("public class ");
    text += simple;
    if (!parsed->superName.isEmpty()) {
        text += QStringLiteral(" extends ") +
                typeFromDescriptor(QStringLiteral("L") + parsed->superName + QLatin1Char(';'));
    }
    if (!parsed->interfaces.isEmpty()) {
        QStringList names;
        for (const QString& interfaceName : parsed->interfaces) {
            names.append(typeFromDescriptor(QStringLiteral("L") + interfaceName + QLatin1Char(';')));
        }
        text += QStringLiteral(" implements ") + names.join(QStringLiteral(", "));
    }
    text += QStringLiteral(" {\n");
    for (const MemberInfo& field : parsed->fields) {
        text += QStringLiteral("    %1 %2;\n").arg(typeFromDescriptor(field.descriptor), field.name);
    }
    for (const MemberInfo& method : parsed->methods) {
        if (method.name.startsWith(QLatin1Char('<'))) {
            continue;
        }
        text += QStringLiteral("    %1 %2(%3);\n")
                    .arg(typeFromDescriptor(method.descriptor.section(QLatin1Char(')'), 1)))
                    .arg(method.name)
                    .arg(parameterTypes(method.descriptor).join(QStringLiteral(", ")));
    }
    text += QStringLiteral("}\n");
    return text;
}

} // namespace loom::java
