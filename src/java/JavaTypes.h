// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>
#include <QStringList>

namespace loom::java {

// Byte and line based range inside a UTF-8 document. Columns are byte
// offsets inside the line, matching Tree-sitter's points.
struct TextRange
{
    int startByte = 0;
    int endByte = 0;
    int startLine = 0;
    int startColumn = 0;
    int endLine = 0;
    int endColumn = 0;

    bool isValid() const { return endByte > startByte; }
    bool contains(int byteOffset) const { return byteOffset >= startByte && byteOffset < endByte; }
};

// A navigation target. When entry is not empty the file lives inside an
// archive (JAR, source JAR or the JDK's src.zip).
struct Location
{
    QString path;
    QString entry;
    int line = 0;
    int column = 0;
    QString label;

    bool isValid() const { return !path.isEmpty(); }
    bool isArchiveEntry() const { return !entry.isEmpty(); }
};

struct MemberInfo
{
    QString name;
    QString descriptor;
    quint16 accessFlags = 0;
};

// Turns "java.util.Map<String, List<Foo>>[]" into "java.util.Map".
inline QString rawTypeName(const QString& typeName)
{
    QString result;
    int depth = 0;
    for (const QChar ch : typeName) {
        if (ch == QLatin1Char('<')) {
            ++depth;
            continue;
        }
        if (ch == QLatin1Char('>')) {
            depth = qMax(0, depth - 1);
            continue;
        }
        if (depth > 0) {
            continue;
        }
        if (ch == QLatin1Char('[') || ch == QLatin1Char(']') || ch.isSpace()) {
            continue;
        }
        result.append(ch);
    }
    if (result.endsWith(QStringLiteral("..."))) {
        result.chop(3);
    }
    return result;
}

// JVM descriptor -> Java type name: "(Ljava/lang/String;)V" style fragments,
// field descriptors and return types are all supported.
inline QString typeFromDescriptor(const QString& descriptor)
{
    if (descriptor.startsWith(QLatin1Char('L')) && descriptor.endsWith(QLatin1Char(';'))) {
        QString name = descriptor.mid(1, descriptor.size() - 2);
        name.replace(QLatin1Char('/'), QLatin1Char('.'));
        name.replace(QLatin1Char('$'), QLatin1Char('.'));
        return name;
    }
    if (descriptor.startsWith(QLatin1Char('['))) {
        return typeFromDescriptor(descriptor.mid(1)) + QStringLiteral("[]");
    }
    if (descriptor == QStringLiteral("I")) {
        return QStringLiteral("int");
    }
    if (descriptor == QStringLiteral("J")) {
        return QStringLiteral("long");
    }
    if (descriptor == QStringLiteral("Z")) {
        return QStringLiteral("boolean");
    }
    if (descriptor == QStringLiteral("D")) {
        return QStringLiteral("double");
    }
    if (descriptor == QStringLiteral("F")) {
        return QStringLiteral("float");
    }
    if (descriptor == QStringLiteral("S")) {
        return QStringLiteral("short");
    }
    if (descriptor == QStringLiteral("B")) {
        return QStringLiteral("byte");
    }
    if (descriptor == QStringLiteral("C")) {
        return QStringLiteral("char");
    }
    if (descriptor == QStringLiteral("V")) {
        return QStringLiteral("void");
    }
    return {};
}

// Method descriptor -> list of parameter type names.
inline QStringList parameterTypes(const QString& methodDescriptor)
{
    QStringList result;
    const QString parameters = methodDescriptor.section(QLatin1Char('('), 1).section(QLatin1Char(')'), 0, 0);
    int index = 0;
    while (index < parameters.size()) {
        const int start = index;
        while (index < parameters.size() && parameters[index] == QLatin1Char('[')) {
            ++index;
        }
        if (index < parameters.size() && parameters[index] == QLatin1Char('L')) {
            index = parameters.indexOf(QLatin1Char(';'), index);
            if (index < 0) {
                index = parameters.size();
                break;
            }
            ++index;
        } else if (index < parameters.size()) {
            ++index;
        }
        result.append(typeFromDescriptor(parameters.mid(start, index - start)));
    }
    return result;
}

} // namespace loom::java
