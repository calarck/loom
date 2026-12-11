// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace loom {

/**
 * Random access to the lines of a large UTF-8 text file.
 *
 * Only a line-offset index is kept in memory; callers read a bounded number
 * of lines at a time and are responsible for releasing their own copies.
 */
class LargeFileBuffer
{
public:
    bool open(const QString& path, QString* errorMessage = nullptr);
    bool isOpen() const;

    int lineCount() const;
    int pageCount(int linesPerPage) const;
    QStringList readLines(int firstLine, int count) const;

    QString path() const;
    QString lineEnding() const;
    qint64 fileSize() const;

private:
    QString m_path;
    QString m_lineEnding = QStringLiteral("LF");
    QVector<qint64> m_lineOffsets;
    qint64 m_fileSize = 0;
};

} // namespace loom
