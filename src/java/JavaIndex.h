// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "java/JavaTypes.h"

#include <QByteArray>
#include <QHash>
#include <QMutex>
#include <QStringList>
#include <QVector>

#include <memory>
#include <optional>

namespace loom::java {

class ZipArchive;

// FQN -> where the type lives. Source files win over source archives, which
// win over class files with attached sources, which win over bare class files.
class JavaIndex
{
public:
    struct TypeEntry
    {
        QString fqName;
        QString sourcePath;
        QString archivePath;
        QString archiveEntry;
        bool archiveEntryIsSource = false;
        QString sourceArchivePath;
        QString sourceEntry;
        TextRange nameRange;
        // Filled for source files; supertypes become fully qualified after
        // finalize().
        QStringList supertypes;
        QStringList annotations;
        QString packageName;
        QStringList singleTypeImports;
        QStringList onDemandImports;

        bool isSourceFile() const { return !sourcePath.isEmpty(); }
        bool hasSource() const { return isSourceFile() || archiveEntryIsSource || !sourceArchivePath.isEmpty(); }
    };

    JavaIndex() = default;
    ~JavaIndex();

    void addSourceFile(const QString& path);
    void addSourceRoot(const QString& root);
    void addArchive(const QString& archivePath);
    void addSourceArchive(const QString& archivePath);

    // Resolves source supertypes and builds the subtype graph. Call once
    // after all archives and source roots have been added.
    void finalize();

    bool contains(const QString& fqName) const;
    std::optional<TypeEntry> findType(const QString& fqName) const;
    QStringList typeNames() const;
    int typeCount() const;
    QVector<TypeEntry> sourceEntries() const;
    QVector<TypeEntry> allSubtypes(const QString& fqName) const;
    QString readSource(const TypeEntry& entry, QString* error = nullptr) const;
    QByteArray readArchiveEntry(const QString& archivePath, const QString& entry, QString* error = nullptr) const;

private:
    void addTypeEntry(TypeEntry entry);
    ZipArchive* archive(const QString& path) const;
    QString resolveTypeName(const QString& rawName, const QString& package, const QStringList& singleImports,
                            const QStringList& onDemandImports) const;

    QHash<QString, TypeEntry> m_types;
    QHash<QString, QStringList> m_subtypes;
    mutable QHash<QString, std::shared_ptr<ZipArchive>> m_archives;
    mutable QMutex m_archiveMutex;
};

} // namespace loom::java
