// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/ConflictParser.h"

namespace loom {

ConflictDocument parseConflicts(const QString& text)
{
    enum class State
    {
        Normal,
        Ours,
        Base,
        Theirs,
    };

    ConflictDocument document;
    QStringList current;
    ConflictBlock block;
    State state = State::Normal;

    for (const QString& line : text.split(QLatin1Char('\n'))) {
        if (line.startsWith(QStringLiteral("<<<<<<<"))) {
            document.segments.append(current);
            current.clear();
            block = ConflictBlock{};
            state = State::Ours;
            continue;
        }

        if (state == State::Ours && line.startsWith(QStringLiteral("|||||||"))) {
            block.hasBase = true;
            state = State::Base;
            continue;
        }

        if (state != State::Normal && line.startsWith(QStringLiteral("======="))) {
            state = State::Theirs;
            continue;
        }

        if (state != State::Normal && line.startsWith(QStringLiteral(">>>>>>>"))) {
            document.conflicts.append(block);
            block = ConflictBlock{};
            state = State::Normal;
            continue;
        }

        switch (state) {
        case State::Normal:
            current.append(line);
            break;
        case State::Ours:
            block.ours.append(line);
            break;
        case State::Base:
            block.base.append(line);
            break;
        case State::Theirs:
            block.theirs.append(line);
            break;
        }
    }

    document.segments.append(current);
    return document;
}

QString resolveConflicts(const ConflictDocument& document, const QVector<int>& choices)
{
    if (document.segments.isEmpty()) {
        return {};
    }

    QStringList output = document.segments.first();
    for (int i = 0; i < document.conflicts.size(); ++i) {
        const ConflictBlock& conflict = document.conflicts.at(i);
        const int choice = choices.value(i, 0);

        if (choice == 1) {
            output += conflict.theirs;
        } else if (choice == 2) {
            output += conflict.ours;
            output += conflict.theirs;
        } else {
            output += conflict.ours;
        }

        output += document.segments.value(i + 1);
    }

    return output.join(QLatin1Char('\n'));
}

} // namespace loom
