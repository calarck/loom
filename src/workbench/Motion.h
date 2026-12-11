// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QByteArray>
#include <QVariant>

#include <functional>
#include <optional>

class QWidget;

namespace loom {

/**
 * Motion contract shared by the workbench.
 *
 * Durations follow OpenIDEA's token scale: fast 80 ms for small state
 * changes, normal 140 ms for panels and popups, slow 220 ms for larger
 * layout changes. When reduced motion is requested every duration
 * collapses to zero and fade helpers apply their final state immediately.
 */
class Motion
{
public:
    enum class Duration
    {
        Fast = 80,
        Normal = 140,
        Slow = 220,
    };

    static int milliseconds(Duration duration);

    /** Settings override, environment variable or the platform preference. */
    static bool reducedMotion();

    /** Test/system hook: force reduced motion on or off. */
    static void setReducedMotionOverride(std::optional<bool> value);

    /** Fade a widget in without delaying its visibility. */
    static void fadeIn(QWidget* widget, Duration duration = Duration::Normal);

    /** Fade a widget out and run `finished` when the widget is hidden or at once. */
    static void fadeOut(QWidget* widget, std::function<void()> finished = {}, Duration duration = Duration::Normal);

    /** Animate a Qt property; returns the animation object (owned by `target`). */
    static QObject* animate(QObject* target, const QByteArray& property, const QVariant& from, const QVariant& to,
                            Duration duration = Duration::Normal, std::function<void()> finished = {});
};

} // namespace loom
