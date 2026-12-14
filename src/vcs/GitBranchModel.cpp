// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitBranchModel.h"

#include <QRegularExpression>
#include <QStringList>

namespace loom {

namespace {

bool matchesToken(const QString& name, const QString& token)
{
    if (name.contains(token, Qt::CaseInsensitive)) {
        return true;
    }

    // Subsequence match, so "ftr" still finds "feature/foo".
    int position = 0;
    for (const QChar character : name) {
        if (position < token.size() && character.toCaseFolded() == token.at(position).toCaseFolded()) {
            ++position;
        }
    }
    return position == token.size();
}

} // namespace

GitUpstreamState parseUpstreamTrack(const QString& upstream, const QString& track)
{
    GitUpstreamState state;
    state.upstream = upstream.trimmed();
    state.gone = track.contains(QLatin1String("gone"));

    static const QRegularExpression aheadPattern(QStringLiteral("ahead\\s+(\\d+)"));
    static const QRegularExpression behindPattern(QStringLiteral("behind\\s+(\\d+)"));

    const QRegularExpressionMatch aheadMatch = aheadPattern.match(track);
    if (aheadMatch.hasMatch()) {
        state.ahead = aheadMatch.captured(1).toInt();
    }
    const QRegularExpressionMatch behindMatch = behindPattern.match(track);
    if (behindMatch.hasMatch()) {
        state.behind = behindMatch.captured(1).toInt();
    }
    return state;
}

bool branchMatchesFilter(const QString& name, const QString& filter)
{
    const QStringList tokens = filter.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString& token : tokens) {
        if (!matchesToken(name, token)) {
            return false;
        }
    }
    return true;
}

QString branchSyncText(int ahead, int behind)
{
    QStringList parts;
    if (behind > 0) {
        parts.append(QStringLiteral("%1\u2193").arg(behind));
    }
    if (ahead > 0) {
        parts.append(QStringLiteral("%1\u2191").arg(ahead));
    }
    return parts.join(QLatin1Char(' '));
}

} // namespace loom
