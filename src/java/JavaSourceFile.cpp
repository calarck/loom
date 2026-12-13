// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "java/JavaSourceFile.h"

#include <QStringList>

#include <cstring>
#include <utility>

extern "C" const TSLanguage* tree_sitter_java(void);

namespace loom::java {
namespace {

TSNode childByField(TSNode node, const char* name)
{
    return ts_node_child_by_field_name(node, name, uint32_t(std::strlen(name)));
}

bool isTypeDeclaration(TSNode node)
{
    const QString type = ts_node_type(node);
    return type == QStringLiteral("class_declaration") || type == QStringLiteral("interface_declaration") ||
           type == QStringLiteral("enum_declaration") || type == QStringLiteral("record_declaration") ||
           type == QStringLiteral("annotation_type_declaration");
}

DeclKind kindForNode(TSNode node)
{
    const QString type = ts_node_type(node);
    if (type == QStringLiteral("interface_declaration")) {
        return DeclKind::Interface;
    }
    if (type == QStringLiteral("enum_declaration")) {
        return DeclKind::Enum;
    }
    if (type == QStringLiteral("record_declaration")) {
        return DeclKind::Record;
    }
    if (type == QStringLiteral("annotation_type_declaration")) {
        return DeclKind::Annotation;
    }
    return DeclKind::Class;
}

QString textOf(TSNode node, const QByteArray& utf8)
{
    if (ts_node_is_null(node)) {
        return {};
    }
    const uint32_t start = ts_node_start_byte(node);
    const uint32_t end = ts_node_end_byte(node);
    if (end <= start || int(end) > utf8.size()) {
        return {};
    }
    return QString::fromUtf8(utf8.constData() + start, int(end - start));
}

// Collects type names from a supertype container. Generic arguments are not
// followed: "List<String>" yields "List".
void collectTypeNames(TSNode node, const QByteArray& utf8, QStringList& out)
{
    if (ts_node_is_null(node)) {
        return;
    }
    const QString type = ts_node_type(node);
    if (type == QStringLiteral("type_identifier") || type == QStringLiteral("scoped_type_identifier")) {
        out.append(textOf(node, utf8));
        return;
    }
    if (type == QStringLiteral("generic_type") || type == QStringLiteral("array_type") ||
        type == QStringLiteral("annotated_type")) {
        const TSNode base = ts_node_named_child(node, 0);
        if (!ts_node_is_null(base)) {
            collectTypeNames(base, utf8, out);
        }
        return;
    }
    for (uint32_t i = 0; i < ts_node_named_child_count(node); ++i) {
        collectTypeNames(ts_node_named_child(node, i), utf8, out);
    }
}

QString firstTypeName(TSNode node, const QByteArray& utf8)
{
    QStringList names;
    collectTypeNames(node, utf8, names);
    return names.value(0);
}

} // namespace

JavaSourceFile::JavaSourceFile(JavaSourceFile&& other) noexcept
    : m_text(std::move(other.m_text)), m_utf8(std::move(other.m_utf8)), m_tree(other.m_tree),
      m_package(std::move(other.m_package)), m_imports(std::move(other.m_imports)), m_types(std::move(other.m_types))
{
    other.m_tree = nullptr;
}

JavaSourceFile& JavaSourceFile::operator=(JavaSourceFile&& other) noexcept
{
    if (this != &other) {
        if (m_tree) {
            ts_tree_delete(m_tree);
        }
        m_text = std::move(other.m_text);
        m_utf8 = std::move(other.m_utf8);
        m_tree = other.m_tree;
        m_package = std::move(other.m_package);
        m_imports = std::move(other.m_imports);
        m_types = std::move(other.m_types);
        other.m_tree = nullptr;
    }
    return *this;
}

JavaSourceFile::~JavaSourceFile()
{
    if (m_tree) {
        ts_tree_delete(m_tree);
    }
}

JavaSourceFile JavaSourceFile::parse(const QString& text)
{
    JavaSourceFile file;
    file.m_text = text;
    file.m_utf8 = text.toUtf8();

    TSParser* parser = ts_parser_new();
    ts_parser_set_language(parser, tree_sitter_java());
    file.m_tree = ts_parser_parse_string(parser, nullptr, file.m_utf8.constData(), uint32_t(file.m_utf8.size()));
    ts_parser_delete(parser);

    if (file.m_tree) {
        file.extract();
    }
    return file;
}

bool JavaSourceFile::isValid() const { return m_tree != nullptr; }

const QString& JavaSourceFile::text() const { return m_text; }

const QByteArray& JavaSourceFile::utf8() const { return m_utf8; }

QString JavaSourceFile::packageName() const { return m_package; }

const QVector<ImportDecl>& JavaSourceFile::imports() const { return m_imports; }

const QVector<TypeDecl>& JavaSourceFile::types() const { return m_types; }

TSNode JavaSourceFile::rootNode() const { return m_tree ? ts_tree_root_node(m_tree) : TSNode{}; }

const TSTree* JavaSourceFile::tree() const { return m_tree; }

QString JavaSourceFile::nodeText(TSNode node) const { return textOf(node, m_utf8); }

TSNode JavaSourceFile::nodeAt(int byteOffset) const
{
    TSNode current = rootNode();
    if (ts_node_is_null(current)) {
        return current;
    }
    while (true) {
        TSNode next{};
        const uint32_t childCount = ts_node_child_count(current);
        for (uint32_t i = 0; i < childCount; ++i) {
            const TSNode child = ts_node_child(current, i);
            if (byteOffset >= int(ts_node_start_byte(child)) && byteOffset < int(ts_node_end_byte(child))) {
                next = child;
                break;
            }
        }
        if (ts_node_is_null(next)) {
            break;
        }
        current = next;
    }
    return current;
}

TextRange JavaSourceFile::rangeOf(TSNode node)
{
    TextRange range;
    if (ts_node_is_null(node)) {
        return range;
    }
    range.startByte = int(ts_node_start_byte(node));
    range.endByte = int(ts_node_end_byte(node));
    const TSPoint start = ts_node_start_point(node);
    const TSPoint end = ts_node_end_point(node);
    range.startLine = int(start.row);
    range.startColumn = int(start.column);
    range.endLine = int(end.row);
    range.endColumn = int(end.column);
    return range;
}

int JavaSourceFile::byteOffsetForPosition(const QString& text, int line, int character)
{
    int lineStart = 0;
    int currentLine = 0;
    for (int i = 0; i < text.size() && currentLine < line; ++i) {
        if (text[i] == QLatin1Char('\n')) {
            ++currentLine;
            lineStart = i + 1;
        }
    }

    int lineEnd = text.indexOf(QLatin1Char('\n'), lineStart);
    if (lineEnd < 0) {
        lineEnd = text.size();
    }
    const QString lineText = text.mid(lineStart, lineEnd - lineStart);
    const int clamped = qBound(0, character, lineText.size());
    return text.left(lineStart).toUtf8().size() + lineText.left(clamped).toUtf8().size();
}

void JavaSourceFile::extract()
{
    const TSNode root = rootNode();
    const uint32_t count = ts_node_child_count(root);
    for (uint32_t i = 0; i < count; ++i) {
        const TSNode child = ts_node_child(root, i);
        const QString type = ts_node_type(child);
        if (type == QStringLiteral("package_declaration")) {
            for (uint32_t c = 0; c < ts_node_named_child_count(child); ++c) {
                const TSNode part = ts_node_named_child(child, c);
                const QString partType = ts_node_type(part);
                if (partType == QStringLiteral("scoped_identifier") || partType == QStringLiteral("identifier")) {
                    m_package = nodeText(part);
                    break;
                }
            }
        } else if (type == QStringLiteral("import_declaration")) {
            ImportDecl decl;
            QString name = nodeText(child).trimmed();
            name.remove(0, int(std::strlen("import")));
            name = name.trimmed();
            if (name.startsWith(QStringLiteral("static "))) {
                decl.isStatic = true;
                name.remove(0, int(std::strlen("static ")));
                name = name.trimmed();
            }
            if (name.endsWith(QLatin1Char(';'))) {
                name.chop(1);
            }
            name = name.trimmed();
            if (name.endsWith(QStringLiteral(".*"))) {
                decl.onDemand = true;
                name.chop(2);
            }
            decl.name = name;
            decl.range = rangeOf(child);
            m_imports.append(decl);
        } else if (isTypeDeclaration(child)) {
            collectType(child, m_types);
        }
    }
}

void JavaSourceFile::collectType(TSNode node, QVector<TypeDecl>& out)
{
    const TSNode nameNode = childByField(node, "name");
    if (ts_node_is_null(nameNode)) {
        return;
    }

    TypeDecl decl;
    decl.kind = kindForNode(node);
    decl.name = nodeText(nameNode);
    decl.nameRange = rangeOf(nameNode);
    decl.range = rangeOf(node);
    collectAnnotations(node, decl.annotations);

    const TSNode superclass = childByField(node, "superclass");
    if (!ts_node_is_null(superclass)) {
        const QString name = firstTypeName(superclass, m_utf8);
        if (!name.isEmpty()) {
            decl.supertypes.append(name);
        }
    }
    const TSNode interfaces = childByField(node, "interfaces");
    if (!ts_node_is_null(interfaces)) {
        collectTypeNames(interfaces, m_utf8, decl.supertypes);
    }
    for (uint32_t i = 0; i < ts_node_child_count(node); ++i) {
        const TSNode child = ts_node_child(node, i);
        if (QString(ts_node_type(child)) == QStringLiteral("extends_interfaces")) {
            collectTypeNames(child, m_utf8, decl.supertypes);
        }
    }

    TSNode body = childByField(node, "body");
    if (ts_node_is_null(body)) {
        for (uint32_t i = 0; i < ts_node_named_child_count(node); ++i) {
            const TSNode child = ts_node_named_child(node, i);
            if (QString(ts_node_type(child)).endsWith(QStringLiteral("_body"))) {
                body = child;
                break;
            }
        }
    }
    if (!ts_node_is_null(body)) {
        collectMembers(body, decl);
    }
    out.append(decl);
}

void JavaSourceFile::collectMembers(TSNode body, TypeDecl& out)
{
    const uint32_t count = ts_node_child_count(body);
    for (uint32_t i = 0; i < count; ++i) {
        const TSNode child = ts_node_child(body, i);
        const QString type = ts_node_type(child);
        if (isTypeDeclaration(child)) {
            collectType(child, out.nestedTypes);
            continue;
        }

        if (type == QStringLiteral("method_declaration") ||
            type == QStringLiteral("annotation_type_element_declaration")) {
            MemberDecl member;
            const TSNode nameNode = childByField(child, "name");
            if (ts_node_is_null(nameNode)) {
                continue;
            }
            member.kind = DeclKind::Method;
            member.name = nodeText(nameNode);
            member.nameRange = rangeOf(nameNode);
            member.range = rangeOf(child);
            member.typeName = rawTypeName(nodeText(childByField(child, "type")));
            collectAnnotations(child, member.annotations);
            out.members.append(member);
        } else if (type == QStringLiteral("constructor_declaration")) {
            MemberDecl member;
            const TSNode nameNode = childByField(child, "name");
            if (ts_node_is_null(nameNode)) {
                continue;
            }
            member.kind = DeclKind::Constructor;
            member.name = nodeText(nameNode);
            member.nameRange = rangeOf(nameNode);
            member.range = rangeOf(child);
            out.members.append(member);
        } else if (type == QStringLiteral("field_declaration") || type == QStringLiteral("constant_declaration")) {
            const QString typeName = rawTypeName(nodeText(childByField(child, "type")));
            const uint32_t declarators = ts_node_child_count(child);
            for (uint32_t d = 0; d < declarators; ++d) {
                const TSNode declarator = ts_node_child(child, d);
                if (QString(ts_node_type(declarator)) != QStringLiteral("variable_declarator")) {
                    continue;
                }
                const TSNode nameNode = childByField(declarator, "name");
                if (ts_node_is_null(nameNode)) {
                    continue;
                }
                MemberDecl member;
                member.kind = DeclKind::Field;
                member.name = nodeText(nameNode);
                member.nameRange = rangeOf(nameNode);
                member.range = rangeOf(child);
                member.typeName = typeName;
                collectAnnotations(child, member.annotations);
                out.members.append(member);
            }
        } else if (type == QStringLiteral("enum_constant")) {
            MemberDecl member;
            const TSNode nameNode = childByField(child, "name");
            if (ts_node_is_null(nameNode)) {
                continue;
            }
            member.kind = DeclKind::EnumConstant;
            member.name = nodeText(nameNode);
            member.nameRange = rangeOf(nameNode);
            member.range = rangeOf(child);
            out.members.append(member);
        }
    }
}

void JavaSourceFile::collectAnnotations(TSNode node, QStringList& out) const
{
    for (uint32_t i = 0; i < ts_node_child_count(node); ++i) {
        const TSNode child = ts_node_child(node, i);
        if (QString(ts_node_type(child)) != QStringLiteral("modifiers")) {
            continue;
        }
        const auto visit = [&](auto&& self, TSNode current) -> void {
            const QString type = ts_node_type(current);
            if (type == QStringLiteral("marker_annotation") || type == QStringLiteral("annotation")) {
                const TSNode nameNode = childByField(current, "name");
                if (!ts_node_is_null(nameNode)) {
                    out.append(nodeText(nameNode));
                }
                return;
            }
            for (uint32_t c = 0; c < ts_node_named_child_count(current); ++c) {
                self(self, ts_node_named_child(current, c));
            }
        };
        visit(visit, child);
    }
}

} // namespace loom::java
