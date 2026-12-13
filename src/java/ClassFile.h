// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "java/JavaTypes.h"

#include <QByteArray>
#include <QVector>

#include <optional>

namespace loom::java {

struct ParsedClass
{
    QString name; // binary name, e.g. com/example/Outer$Inner
    QString superName;
    QStringList interfaces;
    quint16 accessFlags = 0;
    QVector<MemberInfo> fields;
    QVector<MemberInfo> methods;
    QString sourceFile;

    // "com/example/Outer$Inner" -> "com.example.Outer.Inner"
    QString dottedName() const;
    bool isInterface() const;
};

std::optional<ParsedClass> parseClassFile(const QByteArray& data, QString* error = nullptr);

} // namespace loom::java
