// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "java/JavaTypes.h"

#include <QString>
#include <QVector>

namespace loom::java {

class JavaIndex;

// Resolves the symbol under the cursor to a declaration. The resolver is
// deliberately heuristic: it follows imports, local scopes and one or two
// levels of member access, which covers ordinary navigation without a
// compiler.
class JavaNavigator
{
public:
    explicit JavaNavigator(const JavaIndex* index);

    Location findDefinition(const QString& path, const QString& text, int line, int character) const;
    QVector<Location> findImplementations(const QString& path, const QString& text, int line, int character) const;
    QVector<Location> findSpringBeans(const QString& path, const QString& text, int line, int character) const;
    QVector<Location> findReferences(const QString& path, const QString& text, int line, int character) const;
    // Definition first, then references, without the symbol under the cursor.
    QVector<Location> findNavigationTargets(const QString& path, const QString& text, int line, int character) const;

private:
    const JavaIndex* m_index = nullptr;
};

} // namespace loom::java
