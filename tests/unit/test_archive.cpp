// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "lsp/ArchiveExtractor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>

using namespace loom;

namespace {

QByteArray tarHeader(const QString& name, qint64 size, char type, int mode)
{
    QByteArray header(512, '\0');
    const QByteArray nameBytes = name.toUtf8();
    memcpy(header.data(), nameBytes.constData(), qMin(nameBytes.size(), 100));

    const auto writeOctal = [&header](int offset, int length, quint64 value) {
        const QByteArray text = QByteArray::number(value, 8).rightJustified(length - 1, '0');
        memcpy(header.data() + offset, text.constData(), text.size());
        header[offset + length - 1] = '\0';
    };

    writeOctal(100, 8, static_cast<quint64>(mode));
    writeOctal(124, 12, static_cast<quint64>(size));
    header[156] = type;
    return header;
}

} // namespace

TEST_CASE("tar archive extraction strips the top level directory")
{
    QTemporaryDir destination;
    REQUIRE(destination.isValid());

    QByteArray tar;
    tar += tarHeader(QStringLiteral("node-v1/bin/tool"), 5, '0', 0755);
    tar += QByteArrayLiteral("hello");
    tar += QByteArray(512 - 5, '\0');

    tar += tarHeader(QStringLiteral("node-v1/lib/data.txt"), 3, '0', 0644);
    tar += QByteArrayLiteral("abc");
    tar += QByteArray(512 - 3, '\0');

    tar += QByteArray(1024, '\0');

    QString error;
    REQUIRE(archive::extractTar(tar, destination.path(), &error));

    const QString tool = destination.filePath(QStringLiteral("bin/tool"));
    REQUIRE(QFileInfo::exists(tool));
#ifndef Q_OS_WIN
    // Windows has no executable bit; isExecutable() only recognises known extensions.
    REQUIRE(QFileInfo(tool).isExecutable());
#endif

    QFile data(destination.filePath(QStringLiteral("lib/data.txt")));
    REQUIRE(data.open(QIODevice::ReadOnly));
    REQUIRE(data.readAll() == QByteArrayLiteral("abc"));
}

TEST_CASE("optional real Node.js archive extraction")
{
    const QString archivePath = qEnvironmentVariable("LOOM_TEST_NODE_ARCHIVE");
    if (archivePath.isEmpty()) {
        return;
    }

    QFile archiveFile(archivePath);
    REQUIRE(archiveFile.open(QIODevice::ReadOnly));
    const QByteArray data = archiveFile.readAll();

    QTemporaryDir destination;
    REQUIRE(destination.isValid());

    QString error;
    REQUIRE(archive::extractTarGz(data, destination.path(), &error));
#ifdef Q_OS_WIN
    REQUIRE(QFileInfo::exists(destination.filePath(QStringLiteral("node.exe"))));
#else
    REQUIRE(QFileInfo(destination.filePath(QStringLiteral("bin/node"))).isExecutable());
#endif
}

TEST_CASE("optional real Node.js zip extraction")
{
    const QString archivePath = qEnvironmentVariable("LOOM_TEST_NODE_ZIP");
    if (archivePath.isEmpty()) {
        return;
    }

    QFile archiveFile(archivePath);
    REQUIRE(archiveFile.open(QIODevice::ReadOnly));
    const QByteArray data = archiveFile.readAll();

    QTemporaryDir destination;
    REQUIRE(destination.isValid());

    QString error;
    REQUIRE(archive::extractZip(data, destination.path(), &error));
    REQUIRE(QFileInfo::exists(destination.filePath(QStringLiteral("node.exe"))));
    REQUIRE(QFileInfo::exists(destination.filePath(QStringLiteral("node_modules/npm/bin/npm-cli.js"))));
}
