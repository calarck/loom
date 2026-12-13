// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QByteArray>
#include <QFile>
#include <QHash>
#include <QMutex>
#include <QString>
#include <QStringList>

namespace loom::java {

// Minimal read-only ZIP reader used for JARs, source JARs and src.zip.
// Entries are located through the central directory; reads inflate a single
// entry at a time and are serialized per archive.
class ZipArchive
{
public:
    explicit ZipArchive(QString path);
    ~ZipArchive();

    ZipArchive(const ZipArchive&) = delete;
    ZipArchive& operator=(const ZipArchive&) = delete;

    bool open(QString* error = nullptr);
    bool isOpen() const;
    QString path() const;
    QStringList entryNames() const;
    bool contains(const QString& entry) const;
    QByteArray read(const QString& entry, QString* error = nullptr) const;

private:
    struct Entry
    {
        quint16 method = 0;
        quint32 compressedSize = 0;
        quint32 uncompressedSize = 0;
        quint32 localHeaderOffset = 0;
    };

    QString m_path;
    QHash<QString, Entry> m_entries;
    mutable QFile m_file;
    mutable QMutex m_mutex;
    bool m_open = false;
};

} // namespace loom::java
