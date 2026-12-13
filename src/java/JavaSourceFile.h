// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "java/JavaTypes.h"

#include "tree_sitter/api.h"

#include <QByteArray>
#include <QString>
#include <QVector>

namespace loom::java {

enum class DeclKind
{
    Class,
    Interface,
    Enum,
    Record,
    Annotation,
    Method,
    Constructor,
    Field,
    EnumConstant,
};

struct ImportDecl
{
    QString name;
    bool isStatic = false;
    bool onDemand = false;
    TextRange range;
};

struct MemberDecl
{
    QString name;
    QString typeName;
    DeclKind kind = DeclKind::Field;
    TextRange range;
    TextRange nameRange;
    QStringList annotations;
};

struct TypeDecl
{
    QString name;
    DeclKind kind = DeclKind::Class;
    TextRange range;
    TextRange nameRange;
    QStringList supertypes;
    QStringList annotations;
    QVector<MemberDecl> members;
    QVector<TypeDecl> nestedTypes;
};

// A parsed Java source document. The Tree-sitter tree is owned by this
// object; TSNode values stay valid only while it is alive.
class JavaSourceFile
{
public:
    static JavaSourceFile parse(const QString& text);

    JavaSourceFile(JavaSourceFile&& other) noexcept;
    JavaSourceFile& operator=(JavaSourceFile&& other) noexcept;
    JavaSourceFile(const JavaSourceFile&) = delete;
    JavaSourceFile& operator=(const JavaSourceFile&) = delete;
    ~JavaSourceFile();

    bool isValid() const;
    const QString& text() const;
    const QByteArray& utf8() const;
    QString packageName() const;
    const QVector<ImportDecl>& imports() const;
    const QVector<TypeDecl>& types() const;

    TSNode rootNode() const;
    const TSTree* tree() const;
    TSNode nodeAt(int byteOffset) const;
    QString nodeText(TSNode node) const;

    static TextRange rangeOf(TSNode node);
    static int byteOffsetForPosition(const QString& text, int line, int character);

private:
    JavaSourceFile() = default;

    void extract();
    void collectType(TSNode node, QVector<TypeDecl>& out);
    void collectMembers(TSNode body, TypeDecl& out);
    void collectAnnotations(TSNode node, QStringList& out) const;

    QString m_text;
    QByteArray m_utf8;
    TSTree* m_tree = nullptr;
    QString m_package;
    QVector<ImportDecl> m_imports;
    QVector<TypeDecl> m_types;
};

} // namespace loom::java
