// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/LargeFileBuffer.h"

#include <QFile>
#include <QFileInfo>

namespace loom {

bool LargeFileBuffer::open(const QString& path, QString* errorMessage)
{
    m_path.clear();
    m_lineOffsets.clear();
    m_lineEnding = QStringLiteral("LF");
    m_fileSize = 0;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage) {
            *errorMessage = file.errorString();
        }
        return false;
    }

    m_fileSize = file.size();
    m_lineOffsets.append(0);

    qint64 offset = 0;
    bool previousWasCarriageReturn = false;
    bool sawCarriageReturn = false;
    QByteArray chunk;
    chunk.reserve(1 << 20);

    while (!file.atEnd()) {
        chunk = file.read(1 << 20);
        if (chunk.isEmpty()) {
            break;
        }
        const char* data = chunk.constData();
        for (int index = 0; index < chunk.size(); ++index) {
            const char value = data[index];
            if (value == '\r') {
                previousWasCarriageReturn = true;
                continue;
            }
            if (value == '\n') {
                if (previousWasCarriageReturn) {
                    sawCarriageReturn = true;
                }
                const qint64 next = offset + index + 1;
                if (next < m_fileSize) {
                    m_lineOffsets.append(next);
                }
            }
            previousWasCarriageReturn = false;
        }
        offset += chunk.size();
    }

    if (sawCarriageReturn) {
        m_lineEnding = QStringLiteral("CRLF");
    }
    m_path = QFileInfo(path).absoluteFilePath();
    return true;
}

bool LargeFileBuffer::isOpen() const { return !m_path.isEmpty(); }

int LargeFileBuffer::lineCount() const { return m_lineOffsets.size(); }

int LargeFileBuffer::pageCount(int linesPerPage) const
{
    if (linesPerPage <= 0 || m_lineOffsets.isEmpty()) {
        return 0;
    }
    return (m_lineOffsets.size() + linesPerPage - 1) / linesPerPage;
}

QStringList LargeFileBuffer::readLines(int firstLine, int count) const
{
    QStringList lines;
    if (firstLine < 0 || count <= 0 || firstLine >= m_lineOffsets.size()) {
        return lines;
    }

    const int lastLine = qMin(firstLine + count, m_lineOffsets.size());
    const qint64 start = m_lineOffsets.at(firstLine);
    const qint64 end = lastLine < m_lineOffsets.size() ? m_lineOffsets.at(lastLine) : m_fileSize;

    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly) || !file.seek(start)) {
        return lines;
    }
    QByteArray data = file.read(end - start);

    QString text = QString::fromUtf8(data);
    if (firstLine == 0 && text.startsWith(QChar(0xfeff))) {
        text.remove(0, 1);
    }

    lines = text.split(QLatin1Char('\n'));
    if (!lines.isEmpty() && lines.last().isEmpty() && lines.size() > lastLine - firstLine) {
        lines.removeLast();
    }
    for (QString& line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
    }
    return lines;
}

QString LargeFileBuffer::path() const { return m_path; }

QString LargeFileBuffer::lineEnding() const { return m_lineEnding; }

qint64 LargeFileBuffer::fileSize() const { return m_fileSize; }

} // namespace loom
