// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "java/ZipArchive.h"

#include <QMutexLocker>

#include <zlib.h>

#include <utility>

namespace loom::java {
namespace {

constexpr quint32 kEndOfCentralDirectory = 0x06054b50;
constexpr quint32 kCentralDirectoryEntry = 0x02014b50;
constexpr quint32 kLocalFileHeader = 0x04034b50;
constexpr int kEndOfCentralDirectorySize = 22;
constexpr int kMaxCommentSize = 65535;

quint16 readU16(const QByteArray& data, int offset)
{
    if (offset < 0 || offset + 2 > data.size()) {
        return 0;
    }
    return quint16(quint8(data[offset])) | (quint16(quint8(data[offset + 1])) << 8);
}

quint32 readU32(const QByteArray& data, int offset)
{
    if (offset < 0 || offset + 4 > data.size()) {
        return 0;
    }
    return quint32(quint8(data[offset])) | (quint32(quint8(data[offset + 1])) << 8) |
           (quint32(quint8(data[offset + 2])) << 16) | (quint32(quint8(data[offset + 3])) << 24);
}

bool fail(QString* error, const QString& message)
{
    if (error) {
        *error = message;
    }
    return false;
}

} // namespace

ZipArchive::ZipArchive(QString path) : m_path(std::move(path)) {}

ZipArchive::~ZipArchive() = default;

bool ZipArchive::open(QString* error)
{
    if (m_open) {
        return true;
    }

    m_file.setFileName(m_path);
    if (!m_file.open(QIODevice::ReadOnly)) {
        return fail(error, QStringLiteral("Cannot open archive: %1").arg(m_path));
    }

    const qint64 fileSize = m_file.size();
    if (fileSize < kEndOfCentralDirectorySize) {
        return fail(error, QStringLiteral("Not a ZIP archive: %1").arg(m_path));
    }

    const qint64 tailSize = qMin<qint64>(fileSize, kEndOfCentralDirectorySize + kMaxCommentSize);
    if (!m_file.seek(fileSize - tailSize)) {
        return fail(error, QStringLiteral("Cannot seek in archive: %1").arg(m_path));
    }
    const QByteArray tail = m_file.read(tailSize);

    int eocd = -1;
    for (int i = int(tail.size()) - kEndOfCentralDirectorySize; i >= 0; --i) {
        if (readU32(tail, i) == kEndOfCentralDirectory) {
            eocd = i;
            break;
        }
    }
    if (eocd < 0) {
        return fail(error, QStringLiteral("ZIP end record not found: %1").arg(m_path));
    }

    const quint16 entryCount = readU16(tail, eocd + 10);
    const quint32 directoryOffset = readU32(tail, eocd + 16);
    if (!m_file.seek(directoryOffset)) {
        return fail(error, QStringLiteral("Cannot seek to ZIP directory: %1").arg(m_path));
    }

    QByteArray header(46, Qt::Uninitialized);
    for (quint16 i = 0; i < entryCount; ++i) {
        if (m_file.read(header.data(), header.size()) != header.size()) {
            return fail(error, QStringLiteral("Truncated ZIP directory: %1").arg(m_path));
        }
        if (readU32(header, 0) != kCentralDirectoryEntry) {
            return fail(error, QStringLiteral("Corrupt ZIP directory entry: %1").arg(m_path));
        }

        Entry entry;
        entry.method = readU16(header, 10);
        entry.compressedSize = readU32(header, 20);
        entry.uncompressedSize = readU32(header, 24);
        const quint16 nameLength = readU16(header, 28);
        const quint16 extraLength = readU16(header, 30);
        const quint16 commentLength = readU16(header, 32);
        entry.localHeaderOffset = readU32(header, 42);

        const QByteArray name = m_file.read(nameLength);
        if (name.size() != nameLength) {
            return fail(error, QStringLiteral("Truncated ZIP entry name: %1").arg(m_path));
        }
        m_entries.insert(QString::fromUtf8(name), entry);
        if (!m_file.seek(m_file.pos() + extraLength + commentLength)) {
            return fail(error, QStringLiteral("Cannot skip ZIP entry metadata: %1").arg(m_path));
        }
    }

    m_open = true;
    return true;
}

bool ZipArchive::isOpen() const { return m_open; }

QString ZipArchive::path() const { return m_path; }

QStringList ZipArchive::entryNames() const
{
    QStringList names = m_entries.keys();
    names.sort();
    return names;
}

bool ZipArchive::contains(const QString& entry) const { return m_entries.contains(entry); }

QByteArray ZipArchive::read(const QString& entryName, QString* error) const
{
    const auto it = m_entries.constFind(entryName);
    if (it == m_entries.cend()) {
        fail(error, QStringLiteral("Entry not found: %1").arg(entryName));
        return {};
    }

    QMutexLocker locker(&m_mutex);
    if (!m_file.seek(it->localHeaderOffset)) {
        fail(error, QStringLiteral("Cannot seek to ZIP entry: %1").arg(entryName));
        return {};
    }

    const QByteArray header = m_file.read(30);
    if (header.size() != 30 || readU32(header, 0) != kLocalFileHeader) {
        fail(error, QStringLiteral("Corrupt ZIP entry header: %1").arg(entryName));
        return {};
    }

    const quint16 nameLength = readU16(header, 26);
    const quint16 extraLength = readU16(header, 28);
    if (!m_file.seek(it->localHeaderOffset + 30 + nameLength + extraLength)) {
        fail(error, QStringLiteral("Cannot seek to ZIP entry data: %1").arg(entryName));
        return {};
    }

    const QByteArray compressed = m_file.read(it->compressedSize);
    if (compressed.size() != int(it->compressedSize)) {
        fail(error, QStringLiteral("Truncated ZIP entry: %1").arg(entryName));
        return {};
    }
    if (it->uncompressedSize == 0) {
        return {};
    }
    if (it->method == 0) {
        return compressed;
    }
    if (it->method != 8) {
        fail(error, QStringLiteral("Unsupported ZIP compression method %1").arg(it->method));
        return {};
    }

    QByteArray output(int(it->uncompressedSize), Qt::Uninitialized);
    z_stream stream{};
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(compressed.constData()));
    stream.avail_in = uInt(compressed.size());
    stream.next_out = reinterpret_cast<Bytef*>(output.data());
    stream.avail_out = uInt(output.size());

    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        fail(error, QStringLiteral("Cannot initialize inflate for: %1").arg(entryName));
        return {};
    }
    const int result = inflate(&stream, Z_FINISH);
    inflateEnd(&stream);
    if (result != Z_STREAM_END) {
        fail(error, QStringLiteral("Cannot inflate ZIP entry: %1").arg(entryName));
        return {};
    }
    return output;
}

} // namespace loom::java
