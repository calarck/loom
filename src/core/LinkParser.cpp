// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/LinkParser.h"

#include <QRegularExpression>

namespace loom {

namespace {

void addRange(QVector<LinkRange>& links, int start, int length, const QString& target)
{
    if (length <= 0 || target.isEmpty()) {
        return;
    }
    for (const LinkRange& existing : links) {
        if (start < existing.start + existing.length && existing.start < start + length) {
            return;
        }
    }
    links.append(LinkRange{start, length, target});
}

QString trimUrlTail(QString url)
{
    static const QString trailing = QStringLiteral(".,;:!?)]}\"'");
    while (!url.isEmpty() && trailing.contains(url.back())) {
        url.chop(1);
    }
    return url;
}

} // namespace

QVector<LinkRange> findLinks(const QString& line)
{
    QVector<LinkRange> links;

    // URLs first: they can contain dots, slashes and colons that the file
    // patterns would otherwise claim.
    static const QRegularExpression urlPattern(QStringLiteral(R"(\bhttps?://[^\s<>"']+)"));
    for (auto it = urlPattern.globalMatch(line); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        const QString target = trimUrlTail(match.captured());
        addRange(links, match.capturedStart(), target.size(), target);
    }

    // Bare host:port from connection logs, e.g. "127.0.0.1:8000".
    static const QRegularExpression hostPattern(QStringLiteral(R"(\b(?:localhost|\d{1,3}(?:\.\d{1,3}){3}):\d{2,5}\b)"));
    for (auto it = hostPattern.globalMatch(line); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        addRange(links, match.capturedStart(), match.capturedLength(), match.captured());
    }

    // Python traceback: File "/path/app.py", line 12, in main
    static const QRegularExpression tracebackPattern(QStringLiteral(R"(File ["']([^"']+)["'], line (\d+))"));
    for (auto it = tracebackPattern.globalMatch(line); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        addRange(links, match.capturedStart(), match.capturedLength(),
                 QStringLiteral("%1:%2").arg(match.captured(1), match.captured(2)));
    }

    // Compiler / test runner locations: path/to/file.cpp:42:10
    static const QRegularExpression locationPattern(
        QStringLiteral(R"((?:[A-Za-z]:)?(?:[^\s:()\[\]"'<>]+[\\/])*[^\s:()\[\]"'<>]+\.[A-Za-z0-9_]+:\d+(?::\d+)?)"));
    for (auto it = locationPattern.globalMatch(line); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        addRange(links, match.capturedStart(), match.capturedLength(), match.captured());
    }

    // Absolute paths without a line number.
    static const QRegularExpression pathPattern(
        QStringLiteral(R"((?:[A-Za-z]:[\\/]|/)[^\s:()\[\]"'<>]+\.[A-Za-z0-9_]+)"));
    for (auto it = pathPattern.globalMatch(line); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        addRange(links, match.capturedStart(), match.capturedLength(), match.captured());
    }

    return links;
}

LinkRange linkAt(const QString& line, int column)
{
    for (const LinkRange& link : findLinks(line)) {
        if (column >= link.start && column < link.start + link.length) {
            return link;
        }
    }
    return {};
}

} // namespace loom
