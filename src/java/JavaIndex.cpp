// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "java/JavaIndex.h"

#include "java/JavaSourceFile.h"
#include "java/ZipArchive.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QSet>
#include <QStringList>

namespace loom::java {
namespace {

const QStringList kSkippedDirectories{
    QStringLiteral(".git"),   QStringLiteral(".gradle"), QStringLiteral(".idea"),        QStringLiteral("build"),
    QStringLiteral("target"), QStringLiteral("out"),     QStringLiteral("node_modules"),
};

int sourceRank(const JavaIndex::TypeEntry& entry)
{
    if (entry.isSourceFile()) {
        return 3;
    }
    if (entry.archiveEntryIsSource) {
        return 2;
    }
    if (!entry.sourceArchivePath.isEmpty()) {
        return 1;
    }
    return 0;
}

QString normalizedName(const QString& fqName)
{
    QString name = fqName;
    name.replace(QLatin1Char('$'), QLatin1Char('.'));
    return name;
}

QString siblingSourceArchive(const QString& archivePath)
{
    const QFileInfo info(archivePath);
    const QString candidate = info.absoluteDir().filePath(info.completeBaseName() + QStringLiteral("-sources.jar"));
    return QFileInfo(candidate).isFile() ? QDir::cleanPath(candidate) : QString();
}

} // namespace

JavaIndex::~JavaIndex() = default;

void JavaIndex::addSourceFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QString text = QString::fromUtf8(file.readAll());
    file.close();

    JavaSourceFile source = JavaSourceFile::parse(text);
    if (!source.isValid()) {
        return;
    }
    const QString package = source.packageName();
    QStringList singleImports;
    QStringList onDemandImports;
    for (const ImportDecl& import : source.imports()) {
        if (import.isStatic) {
            continue;
        }
        if (import.onDemand) {
            onDemandImports.append(import.name);
        } else {
            singleImports.append(import.name);
        }
    }

    const auto addType = [this, &path, &package, &singleImports,
                          &onDemandImports](const auto& self, const TypeDecl& type, const QString& prefix) -> void {
        const QString qualified = prefix.isEmpty() ? type.name : prefix + QLatin1Char('.') + type.name;
        TypeEntry entry;
        entry.fqName = qualified;
        entry.sourcePath = path;
        entry.nameRange = type.nameRange;
        entry.supertypes = type.supertypes;
        entry.annotations = type.annotations;
        entry.packageName = package;
        entry.singleTypeImports = singleImports;
        entry.onDemandImports = onDemandImports;
        addTypeEntry(entry);
        for (const TypeDecl& nested : type.nestedTypes) {
            self(self, nested, qualified);
        }
    };
    for (const TypeDecl& type : source.types()) {
        addType(addType, type, package);
    }
}

void JavaIndex::addSourceRoot(const QString& root)
{
    QDirIterator iterator(root, QStringList{QStringLiteral("*.java")}, QDir::Files, QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        QString normalized = path;
        normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
        bool skipped = false;
        for (const QString& segment : normalized.split(QLatin1Char('/'))) {
            if (kSkippedDirectories.contains(segment)) {
                skipped = true;
                break;
            }
        }
        if (!skipped) {
            addSourceFile(path);
        }
    }
}

void JavaIndex::addArchive(const QString& archivePath)
{
    ZipArchive zip(archivePath);
    QString error;
    if (!zip.open(&error)) {
        return;
    }

    const QString sources = siblingSourceArchive(archivePath);
    const QString normalizedArchive = QDir::cleanPath(archivePath);
    for (const QString& entry : zip.entryNames()) {
        if (!entry.endsWith(QStringLiteral(".class"))) {
            continue;
        }
        if (entry.startsWith(QStringLiteral("META-INF/"))) {
            continue;
        }
        const QString fileName = entry.section(QLatin1Char('/'), -1);
        if (fileName == QStringLiteral("module-info.class") || fileName == QStringLiteral("package-info.class")) {
            continue;
        }

        TypeEntry type;
        type.archivePath = normalizedArchive;
        type.archiveEntry = entry;
        type.fqName = normalizedName(entry.left(entry.size() - int(QStringLiteral(".class").size())));
        type.fqName.replace(QLatin1Char('/'), QLatin1Char('.'));
        if (!sources.isEmpty()) {
            QString outer = entry.left(entry.size() - int(QStringLiteral(".class").size()));
            const int dollar = outer.indexOf(QLatin1Char('$'));
            if (dollar >= 0) {
                outer.truncate(dollar);
            }
            type.sourceArchivePath = sources;
            type.sourceEntry = outer + QStringLiteral(".java");
        }
        addTypeEntry(type);
    }
}

void JavaIndex::addSourceArchive(const QString& archivePath)
{
    ZipArchive zip(archivePath);
    QString error;
    if (!zip.open(&error)) {
        return;
    }

    for (const QString& entry : zip.entryNames()) {
        if (!entry.endsWith(QStringLiteral(".java"))) {
            continue;
        }
        QString path = entry.left(entry.size() - int(QStringLiteral(".java").size()));
        QStringList parts = path.split(QLatin1Char('/'));
        // The JDK's src.zip is laid out as <module>/<package path>/<Class>.java.
        if (!parts.isEmpty() && parts.first().contains(QLatin1Char('.'))) {
            parts.removeFirst();
        }
        if (parts.isEmpty()) {
            continue;
        }

        TypeEntry type;
        type.fqName = parts.join(QLatin1Char('.'));
        type.archivePath = QDir::cleanPath(archivePath);
        type.archiveEntry = entry;
        type.archiveEntryIsSource = true;
        addTypeEntry(type);
    }
}

void JavaIndex::finalize()
{
    m_subtypes.clear();
    for (auto it = m_types.begin(); it != m_types.end(); ++it) {
        TypeEntry& entry = it.value();
        if (!entry.isSourceFile()) {
            continue;
        }
        QStringList resolved;
        for (const QString& raw : entry.supertypes) {
            QString name = resolveTypeName(raw, entry.packageName, entry.singleTypeImports, entry.onDemandImports);
            if (name.isEmpty() && m_types.contains(raw)) {
                name = raw;
            }
            if (!name.isEmpty() && !resolved.contains(name)) {
                resolved.append(name);
            }
        }
        entry.supertypes = resolved;
        for (const QString& super : resolved) {
            m_subtypes[super].append(entry.fqName);
        }
    }
}

bool JavaIndex::contains(const QString& fqName) const { return m_types.contains(normalizedName(fqName)); }

std::optional<JavaIndex::TypeEntry> JavaIndex::findType(const QString& fqName) const
{
    const auto it = m_types.constFind(normalizedName(fqName));
    if (it == m_types.cend()) {
        return std::nullopt;
    }
    return *it;
}

QStringList JavaIndex::typeNames() const
{
    QStringList names = m_types.keys();
    names.sort();
    return names;
}

int JavaIndex::typeCount() const { return int(m_types.size()); }

QVector<JavaIndex::TypeEntry> JavaIndex::sourceEntries() const
{
    QVector<TypeEntry> entries;
    for (const TypeEntry& entry : m_types) {
        if (entry.isSourceFile()) {
            entries.append(entry);
        }
    }
    return entries;
}

QVector<JavaIndex::TypeEntry> JavaIndex::allSubtypes(const QString& fqName) const
{
    QVector<TypeEntry> result;
    QSet<QString> visited{fqName};
    QStringList queue{fqName};
    while (!queue.isEmpty()) {
        const QString current = queue.takeFirst();
        for (const QString& subtype : m_subtypes.value(current)) {
            if (visited.contains(subtype)) {
                continue;
            }
            visited.insert(subtype);
            if (auto entry = findType(subtype)) {
                result.append(*entry);
            }
            queue.append(subtype);
        }
    }
    return result;
}

QString JavaIndex::resolveTypeName(const QString& rawName, const QString& package, const QStringList& singleImports,
                                   const QStringList& onDemandImports) const
{
    const QString name = rawTypeName(rawName);
    if (name.isEmpty()) {
        return {};
    }
    if (m_types.contains(name)) {
        return name;
    }

    const QString first = name.section(QLatin1Char('.'), 0, 0);
    const QString rest = name.section(QLatin1Char('.'), 1);
    for (const QString& import : singleImports) {
        if (import == name) {
            return name;
        }
        if (import.section(QLatin1Char('.'), -1) == first) {
            const QString candidate = rest.isEmpty() ? import : import + QLatin1Char('.') + rest;
            if (m_types.contains(candidate)) {
                return candidate;
            }
        }
    }
    if (!package.isEmpty()) {
        const QString candidate = package + QLatin1Char('.') + name;
        if (m_types.contains(candidate)) {
            return candidate;
        }
    }
    for (const QString& import : onDemandImports) {
        const QString candidate = import + QLatin1Char('.') + name;
        if (m_types.contains(candidate)) {
            return candidate;
        }
    }
    const QString lang = QStringLiteral("java.lang.") + name;
    if (m_types.contains(lang)) {
        return lang;
    }
    return {};
}

QString JavaIndex::readSource(const TypeEntry& entry, QString* error) const
{
    if (!entry.sourcePath.isEmpty()) {
        QFile file(entry.sourcePath);
        if (!file.open(QIODevice::ReadOnly)) {
            if (error) {
                *error = QStringLiteral("Cannot open source file: %1").arg(entry.sourcePath);
            }
            return {};
        }
        return QString::fromUtf8(file.readAll());
    }
    if (entry.archiveEntryIsSource) {
        return QString::fromUtf8(readArchiveEntry(entry.archivePath, entry.archiveEntry, error));
    }
    if (!entry.sourceArchivePath.isEmpty()) {
        return QString::fromUtf8(readArchiveEntry(entry.sourceArchivePath, entry.sourceEntry, error));
    }
    if (error) {
        *error = QStringLiteral("No source available for %1").arg(entry.fqName);
    }
    return {};
}

QByteArray JavaIndex::readArchiveEntry(const QString& archivePath, const QString& entry, QString* error) const
{
    ZipArchive* zip = archive(archivePath);
    if (!zip) {
        if (error) {
            *error = QStringLiteral("Cannot open archive: %1").arg(archivePath);
        }
        return {};
    }
    return zip->read(entry, error);
}

void JavaIndex::addTypeEntry(TypeEntry entry)
{
    entry.fqName = normalizedName(entry.fqName);
    const auto existing = m_types.constFind(entry.fqName);
    if (existing != m_types.cend() && sourceRank(*existing) >= sourceRank(entry)) {
        return;
    }
    m_types.insert(entry.fqName, entry);
}

ZipArchive* JavaIndex::archive(const QString& path) const
{
    QMutexLocker locker(&m_archiveMutex);
    const QString key = QDir::cleanPath(path);
    auto it = m_archives.find(key);
    if (it != m_archives.end()) {
        return it->get();
    }
    auto zip = std::make_shared<ZipArchive>(key);
    if (!zip->open()) {
        return nullptr;
    }
    ZipArchive* raw = zip.get();
    m_archives.insert(key, std::move(zip));
    return raw;
}

} // namespace loom::java
