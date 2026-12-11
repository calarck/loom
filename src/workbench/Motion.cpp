// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/Motion.h"

#include "settings/Settings.h"

#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QWidget>

namespace loom {

namespace {
std::optional<bool> s_reducedMotionOverride;

bool environmentRequestsReducedMotion()
{
    const QString value = qEnvironmentVariable("LOOM_REDUCED_MOTION").trimmed().toLower();
    return !value.isEmpty() && value != QStringLiteral("0") && value != QStringLiteral("false") &&
           value != QStringLiteral("off");
}
} // namespace

int Motion::milliseconds(Duration duration)
{
    if (reducedMotion()) {
        return 0;
    }
    return int(duration);
}

bool Motion::reducedMotion()
{
    if (s_reducedMotionOverride.has_value()) {
        return *s_reducedMotionOverride;
    }
    if (environmentRequestsReducedMotion()) {
        return true;
    }
    return SettingsService::instance().settings().reducedMotion;
}

void Motion::setReducedMotionOverride(std::optional<bool> value) { s_reducedMotionOverride = value; }

QObject* Motion::animate(QObject* target, const QByteArray& property, const QVariant& from, const QVariant& to,
                         Duration duration, std::function<void()> finished)
{
    if (!target) {
        return nullptr;
    }

    if (milliseconds(duration) == 0) {
        target->setProperty(property.constData(), to);
        if (finished) {
            finished();
        }
        return nullptr;
    }

    auto* animation = new QPropertyAnimation(target, property, target);
    animation->setDuration(milliseconds(duration));
    animation->setStartValue(from);
    animation->setEndValue(to);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    QObject::connect(animation, &QPropertyAnimation::finished, target, [animation, finished] {
        if (finished) {
            finished();
        }
        animation->deleteLater();
    });
    animation->start();
    return animation;
}

void Motion::fadeIn(QWidget* widget, Duration duration)
{
    if (!widget) {
        return;
    }
    widget->show();
    if (milliseconds(duration) == 0 || widget->graphicsEffect()) {
        return;
    }

    auto* effect = new QGraphicsOpacityEffect(widget);
    effect->setOpacity(0.0);
    widget->setGraphicsEffect(effect);

    auto* animation = new QPropertyAnimation(effect, "opacity", widget);
    animation->setDuration(milliseconds(duration));
    animation->setStartValue(0.0);
    animation->setEndValue(1.0);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    QObject::connect(animation, &QPropertyAnimation::finished, widget, [widget, animation] {
        widget->setGraphicsEffect(nullptr);
        animation->deleteLater();
    });
    animation->start();
}

void Motion::fadeOut(QWidget* widget, std::function<void()> finished, Duration duration)
{
    if (!widget) {
        if (finished) {
            finished();
        }
        return;
    }

    if (milliseconds(duration) == 0 || widget->graphicsEffect()) {
        widget->hide();
        if (finished) {
            finished();
        }
        return;
    }

    auto* effect = new QGraphicsOpacityEffect(widget);
    effect->setOpacity(1.0);
    widget->setGraphicsEffect(effect);

    auto* animation = new QPropertyAnimation(effect, "opacity", widget);
    animation->setDuration(milliseconds(duration));
    animation->setStartValue(1.0);
    animation->setEndValue(0.0);
    animation->setEasingCurve(QEasingCurve::InCubic);
    QObject::connect(animation, &QPropertyAnimation::finished, widget, [widget, animation, finished] {
        widget->hide();
        widget->setGraphicsEffect(nullptr);
        animation->deleteLater();
        if (finished) {
            finished();
        }
    });
    animation->start();
}

} // namespace loom
