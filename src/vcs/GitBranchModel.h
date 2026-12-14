// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>

namespace loom {

/// Tracking state of a local branch, parsed from `git for-each-ref`'s
/// %(upstream:short) and %(upstream:track) fields.
struct GitUpstreamState
{
    QString upstream;
    int ahead = 0;
    int behind = 0;
    bool gone = false;
};

/// Parses a %(upstream:track) value such as "[ahead 1, behind 2]", "[gone]"
/// or an empty string when the branch is in sync.
GitUpstreamState parseUpstreamTrack(const QString& upstream, const QString& track);

/// Case-insensitive branch filter. Every whitespace-separated token must match
/// the name either as a substring or as a subsequence, mirroring the name
/// matcher IntelliJ's branch popup uses.
bool branchMatchesFilter(const QString& name, const QString& filter);

/// Compact sync counters for the popup ("2↓ 1↑"), empty when in sync.
QString branchSyncText(int ahead, int behind);

} // namespace loom
