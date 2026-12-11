// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "lsp/ArchiveExtractor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QtEndian>

#include <zlib.h>

namespace loom::archive {

namespace {

void setError(QString* error, const QString& message)
{
    if (error) {
        *error = message;
    }
}

QByteArray inflateData(const QByteArray& data, int windowBits, QString* error)
{
    if (data.isEmpty()) {
        return {};
    }

    z_stream stream{};
    if (inflateInit2(&stream, windowBits) != Z_OK) {
        setError(error, QStringLiteral("Could not initialize zlib."));
        return {};
    }

    QByteArray output;
    char buffer[65536];
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.constData()));
    stream.avail_in = static_cast<uInt>(data.size());

    int result = Z_OK;
    while (result != Z_STREAM_END) {
        stream.next_out = reinterpret_cast<Bytef*>(buffer);
        stream.avail_out = sizeof(buffer);
        result = inflate(&stream, Z_NO_FLUSH);
        if (result != Z_OK && result != Z_STREAM_END) {
            setError(error, QStringLiteral("Archive decompression failed."));
            inflateEnd(&stream);
            return {};
        }
        output.append(buffer, static_cast<int>(sizeof(buffer) - stream.avail_out));
    }

    inflateEnd(&stream);
    return output;
}

QString fieldString(const char* data, int offset, int length)
{
    int actual = 0;
    while (actual < length && data[offset + actual] != '\0') {
        ++actual;
    }
    return QString::fromUtf8(data + offset, actual);
}

qint64 fieldOctal(const char* data, int offset, int length)
{
    qint64 value = 0;
    for (int i = 0; i < length; ++i) {
        const char c = data[offset + i];
        if (c == '\0' || c == ' ') {
            continue;
        }
        if (c < '0' || c > '7') {
            break;
        }
        value = value * 8 + (c - '0');
    }
    return value;
}

QString sanitizedPath(const QString& rawName)
{
    QString name = rawName;
    name.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (name.startsWith(QStringLiteral("./"))) {
        name.remove(0, 2);
    }

    QStringList parts;
    for (const QString& part : name.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (part == QStringLiteral(".")) {
            continue;
        }
        if (part == QStringLiteral("..")) {
            return {};
        }
        parts.append(part);
    }

    if (parts.size() <= 1) {
        return {};
    }
    parts.removeFirst();
    const QString relative = parts.join(QLatin1Char('/'));
    if (relative.isEmpty() || QDir::isAbsolutePath(relative)) {
        return {};
    }
    return relative;
}

QFile::Permissions permissionsFromMode(int mode)
{
    QFile::Permissions permissions;
    if (mode & 0400) {
        permissions |= QFileDevice::ReadOwner;
    }
    if (mode & 0200) {
        permissions |= QFileDevice::WriteOwner;
    }
    if (mode & 0100) {
        permissions |= QFileDevice::ExeOwner;
    }
    if (mode & 0040) {
        permissions |= QFileDevice::ReadGroup;
    }
    if (mode & 0020) {
        permissions |= QFileDevice::WriteGroup;
    }
    if (mode & 0010) {
        permissions |= QFileDevice::ExeGroup;
    }
    if (mode & 0004) {
        permissions |= QFileDevice::ReadOther;
    }
    if (mode & 0002) {
        permissions |= QFileDevice::WriteOther;
    }
    if (mode & 0001) {
        permissions |= QFileDevice::ExeOther;
    }
    return permissions;
}

bool writeEntry(const QString& destination, const QString& relative, const QByteArray& payload, int mode,
                QString* error)
{
    if (relative.isEmpty()) {
        return true;
    }

    const QString path = QDir(destination).filePath(relative);
    QDir().mkpath(QFileInfo(path).absolutePath());

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setError(error, QStringLiteral("Could not write %1: %2").arg(path, file.errorString()));
        return false;
    }
    file.write(payload);
    file.close();

    if (mode != 0) {
        file.setPermissions(permissionsFromMode(mode));
    }
    return true;
}

QString paxPath(const QByteArray& payload)
{
    int offset = 0;
    while (offset < payload.size()) {
        const int space = payload.indexOf(' ', offset);
        if (space < 0) {
            break;
        }
        bool ok = false;
        const int length = payload.mid(offset, space - offset).toInt(&ok);
        if (!ok || length <= 0 || offset + length > payload.size()) {
            break;
        }

        const QByteArray record = payload.mid(space + 1, offset + length - space - 1);
        if (record.startsWith("path=")) {
            QByteArray value = record.mid(5);
            if (value.endsWith('\n')) {
                value.chop(1);
            }
            while (value.endsWith('\0')) {
                value.chop(1);
            }
            return QString::fromUtf8(value);
        }
        offset += length;
    }
    return {};
}

quint16 littleEndian16(const char* data) { return qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data)); }
quint32 littleEndian32(const char* data) { return qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(data)); }

} // namespace

QByteArray gunzip(const QByteArray& data, QString* error) { return inflateData(data, 15 + 16, error); }

bool extractTar(const QByteArray& data, const QString& destination, QString* error)
{
    QDir().mkpath(destination);

    int offset = 0;
    QString longName;
    QString paxName;

    while (offset + 512 <= data.size()) {
        const char* header = data.constData() + offset;

        bool empty = true;
        for (int i = 0; i < 512; ++i) {
            if (header[i] != '\0') {
                empty = false;
                break;
            }
        }
        if (empty) {
            break;
        }

        QString name = fieldString(header, 0, 100);
        const QString prefix = fieldString(header, 345, 155);
        if (!prefix.isEmpty()) {
            name = prefix + QLatin1Char('/') + name;
        }

        const qint64 size = fieldOctal(header, 124, 12);
        const int mode = static_cast<int>(fieldOctal(header, 100, 8));
        const char type = header[156];
        const QString linkName = fieldString(header, 157, 100);

        offset += 512;
        if (size < 0 || offset + size > data.size()) {
            setError(error, QStringLiteral("Truncated tar archive."));
            return false;
        }

        const QByteArray payload = data.mid(offset, static_cast<int>(size));
        offset += ((size + 511) / 512) * 512;

        if (type == 'L') {
            QByteArray longBytes = payload;
            while (longBytes.endsWith('\0')) {
                longBytes.chop(1);
            }
            longName = QString::fromUtf8(longBytes);
            continue;
        }
        if (type == 'x') {
            paxName = paxPath(payload);
            continue;
        }
        if (type == 'g') {
            continue;
        }

        if (!longName.isEmpty()) {
            name = longName;
            longName.clear();
        }
        if (!paxName.isEmpty()) {
            name = paxName;
            paxName.clear();
        }

        const QString relative = sanitizedPath(name);
        if (relative.isEmpty()) {
            continue;
        }

        const QString path = QDir(destination).filePath(relative);
        if (type == '5') {
            QDir().mkpath(path);
            continue;
        }
        if (type == '2') {
            QDir().mkpath(QFileInfo(path).absolutePath());
            QFile::remove(path);
            if (!QFile::link(linkName, path)) {
                setError(error, QStringLiteral("Could not create link %1.").arg(path));
                return false;
            }
            continue;
        }
        if (type == '1') {
            const QString target = QDir(destination).filePath(sanitizedPath(linkName));
            QDir().mkpath(QFileInfo(path).absolutePath());
            QFile::remove(path);
            if (!QFile::copy(target, path)) {
                setError(error, QStringLiteral("Could not create hard link %1.").arg(path));
                return false;
            }
            continue;
        }
        if (type != '0' && type != '\0') {
            continue;
        }

        if (!writeEntry(destination, relative, payload, mode, error)) {
            return false;
        }
    }

    return true;
}

bool extractTarGz(const QByteArray& data, const QString& destination, QString* error)
{
    const QByteArray tar = gunzip(data, error);
    if (tar.isEmpty()) {
        if (error && error->isEmpty()) {
            setError(error, QStringLiteral("Empty archive."));
        }
        return false;
    }
    return extractTar(tar, destination, error);
}

bool extractZip(const QByteArray& data, const QString& destination, QString* error)
{
    QDir().mkpath(destination);

    int endOfCentralDirectory = -1;
    const int lowest = qMax(0, data.size() - 65557);
    for (int i = data.size() - 22; i >= lowest; --i) {
        if (littleEndian32(data.constData() + i) == 0x06054b50) {
            endOfCentralDirectory = i;
            break;
        }
    }
    if (endOfCentralDirectory < 0) {
        setError(error, QStringLiteral("Not a zip archive."));
        return false;
    }

    const quint16 entryCount = littleEndian16(data.constData() + endOfCentralDirectory + 10);
    quint32 centralOffset = littleEndian32(data.constData() + endOfCentralDirectory + 16);
    int position = static_cast<int>(centralOffset);

    for (quint16 entry = 0; entry < entryCount; ++entry) {
        if (position + 46 > data.size() || littleEndian32(data.constData() + position) != 0x02014b50) {
            setError(error, QStringLiteral("Corrupt zip central directory."));
            return false;
        }

        const quint16 method = littleEndian16(data.constData() + position + 10);
        const quint32 compressedSize = littleEndian32(data.constData() + position + 20);
        const quint16 nameLength = littleEndian16(data.constData() + position + 28);
        const quint16 extraLength = littleEndian16(data.constData() + position + 30);
        const quint16 commentLength = littleEndian16(data.constData() + position + 32);
        const quint32 externalAttributes = littleEndian32(data.constData() + position + 38);
        const quint32 localOffset = littleEndian32(data.constData() + position + 42);
        const QByteArray entryName = data.mid(position + 46, nameLength);
        position += 46 + nameLength + extraLength + commentLength;

        if (localOffset + 30 > static_cast<quint32>(data.size()) ||
            littleEndian32(data.constData() + localOffset) != 0x04034b50) {
            setError(error, QStringLiteral("Corrupt zip local header."));
            return false;
        }

        const quint16 localNameLength = littleEndian16(data.constData() + localOffset + 26);
        const quint16 localExtraLength = littleEndian16(data.constData() + localOffset + 28);
        const int dataStart = static_cast<int>(localOffset) + 30 + localNameLength + localExtraLength;
        if (dataStart + static_cast<int>(compressedSize) > data.size()) {
            setError(error, QStringLiteral("Truncated zip entry."));
            return false;
        }

        const QByteArray compressed = data.mid(dataStart, static_cast<int>(compressedSize));
        QByteArray payload;
        if (method == 0) {
            payload = compressed;
        } else if (method == 8) {
            QString inflateError;
            payload = inflateData(compressed, -15, &inflateError);
            if (!inflateError.isEmpty()) {
                setError(error, inflateError);
                return false;
            }
        } else {
            continue;
        }

        const QString name = QString::fromUtf8(entryName);
        const QString relative = sanitizedPath(name);
        if (relative.isEmpty()) {
            continue;
        }

        const quint32 unixMode = (externalAttributes >> 16) & 0xffff;
        const QString path = QDir(destination).filePath(relative);
        if (name.endsWith(QLatin1Char('/'))) {
            QDir().mkpath(path);
            continue;
        }
        if ((unixMode & 0170000) == 0120000) {
            QDir().mkpath(QFileInfo(path).absolutePath());
            QFile::remove(path);
            QFile::link(QString::fromUtf8(payload), path);
            continue;
        }

        if (!writeEntry(destination, relative, payload, static_cast<int>(unixMode & 0777), error)) {
            return false;
        }
    }

    return true;
}

} // namespace loom::archive
