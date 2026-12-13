// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "java/JavaNavigator.h"

#include "java/ClassFile.h"
#include "java/JavaIndex.h"
#include "java/JavaSourceFile.h"

#include <QSet>

#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <optional>

namespace loom::java {
namespace {

TSNode childByField(TSNode node, const char* name)
{
    return ts_node_child_by_field_name(node, name, uint32_t(std::strlen(name)));
}

QString nodeType(TSNode node) { return ts_node_is_null(node) ? QString() : QString::fromUtf8(ts_node_type(node)); }

bool isIdentifierType(const QString& type)
{
    return type == QStringLiteral("identifier") || type == QStringLiteral("type_identifier");
}

bool isTypeDeclaration(const QString& type)
{
    return type == QStringLiteral("class_declaration") || type == QStringLiteral("interface_declaration") ||
           type == QStringLiteral("enum_declaration") || type == QStringLiteral("record_declaration") ||
           type == QStringLiteral("annotation_type_declaration");
}

QString dottedBinaryName(const QString& name)
{
    QString result = name;
    result.replace(QLatin1Char('/'), QLatin1Char('.'));
    result.replace(QLatin1Char('$'), QLatin1Char('.'));
    return result;
}

// UTF-16 column for a byte column on the given line.
int utf16Column(const QString& text, int line, int byteColumn)
{
    int lineStart = 0;
    for (int i = 0; i < line && lineStart < text.size(); ++i) {
        const int newline = text.indexOf(QLatin1Char('\n'), lineStart);
        if (newline < 0) {
            return byteColumn;
        }
        lineStart = newline + 1;
    }
    int lineEnd = text.indexOf(QLatin1Char('\n'), lineStart);
    if (lineEnd < 0) {
        lineEnd = text.size();
    }
    const QString lineText = text.mid(lineStart, lineEnd - lineStart);
    const QByteArray prefix = lineText.toUtf8().left(byteColumn);
    return QString::fromUtf8(prefix).size();
}

const TypeDecl* findTypeDecl(const JavaSourceFile& source, const QString& fqName)
{
    QStringList parts = fqName.split(QLatin1Char('.'));
    if (!source.packageName().isEmpty()) {
        const QStringList package = source.packageName().split(QLatin1Char('.'));
        if (parts.mid(0, package.size()) != package) {
            return nullptr;
        }
        parts = parts.mid(package.size());
    }

    const TypeDecl* current = nullptr;
    const QVector<TypeDecl>* list = &source.types();
    for (const QString& part : parts) {
        current = nullptr;
        for (const TypeDecl& type : *list) {
            if (type.name == part) {
                current = &type;
                break;
            }
        }
        if (!current) {
            return nullptr;
        }
        list = &current->nestedTypes;
    }
    return current;
}

QStringList simpleAnnotationNames(const QStringList& annotations)
{
    QStringList result;
    for (const QString& annotation : annotations) {
        result.append(annotation.section(QLatin1Char('.'), -1));
    }
    return result;
}

bool hasAnyAnnotation(const QStringList& annotations, std::initializer_list<QString> names)
{
    const QStringList simple = simpleAnnotationNames(annotations);
    for (const QString& name : names) {
        if (simple.contains(name)) {
            return true;
        }
    }
    return false;
}

QString capitalize(const QString& name)
{
    if (name.isEmpty()) {
        return name;
    }
    return name.left(1).toUpper() + name.mid(1);
}

QString sourcePathFor(const JavaIndex::TypeEntry& entry)
{
    if (!entry.sourcePath.isEmpty()) {
        return entry.sourcePath;
    }
    return entry.archiveEntryIsSource ? entry.archivePath : entry.sourceArchivePath;
}

QString sourceEntryFor(const JavaIndex::TypeEntry& entry)
{
    if (!entry.sourcePath.isEmpty()) {
        return {};
    }
    return entry.archiveEntryIsSource ? entry.archiveEntry : entry.sourceEntry;
}

struct Context
{
    const JavaSourceFile& source;
    QString path;
    QString packageName;
    QVector<ImportDecl> imports;
};

struct VariableDecl
{
    QString typeName;
    TextRange nameRange;
};

class Resolver
{
public:
    explicit Resolver(const JavaIndex& index) : m_index(index) {}

    Location findDefinition(const QString& path, const QString& text, int line, int character);
    QVector<Location> findImplementations(const QString& path, const QString& text, int line, int character);
    QVector<Location> findSpringBeans(const QString& path, const QString& text, int line, int character);
    QVector<Location> findReferences(const QString& path, const QString& text, int line, int character);

private:
    struct MemberLookup
    {
        Location location;
        QString typeName;
        QString ownerType;
        bool isMethod = false;
    };

    struct SynthesizedMember
    {
        QString typeName;
        TextRange nameRange;
        bool isMethod = false;
    };

    QString resolveTypeName(const QString& rawName, const QString& package, const QVector<ImportDecl>& imports) const;
    QString enclosingTypeFqn(const Context& context, TSNode node) const;
    std::optional<VariableDecl> findVariable(const Context& context, TSNode node, const QString& name,
                                             int offset) const;
    QString expressionType(const Context& context, TSNode expression, int offset, int depth) const;
    std::optional<MemberLookup> lookupMember(const QString& typeName, const QString& memberName, bool preferMethod,
                                             int depth) const;
    std::optional<SynthesizedMember> lombokMember(const TypeDecl& type, const QString& memberName) const;
    QString typeAt(const Context& context, TSNode identifier, int offset) const;
    Location typeLocation(const JavaIndex::TypeEntry& entry) const;
    Location importLocation(const Context& context, int offset) const;

    Location locate(const QString& text, const QString& path, const QString& entry, const TextRange& range,
                    const QString& label) const;

    const JavaIndex& m_index;
};

Location Resolver::locate(const QString& text, const QString& path, const QString& entry, const TextRange& range,
                          const QString& label) const
{
    Location location;
    location.path = path;
    location.entry = entry;
    location.line = range.startLine;
    location.column = utf16Column(text, range.startLine, range.startColumn);
    location.label = label;
    return location;
}

QString Resolver::resolveTypeName(const QString& rawName, const QString& package,
                                  const QVector<ImportDecl>& imports) const
{
    const QString name = rawTypeName(rawName);
    if (name.isEmpty()) {
        return {};
    }
    if (m_index.contains(name)) {
        return name;
    }

    const QString first = name.section(QLatin1Char('.'), 0, 0);
    const QString rest = name.section(QLatin1Char('.'), 1);

    for (const ImportDecl& import : imports) {
        if (import.onDemand || import.isStatic) {
            continue;
        }
        if (import.name == name) {
            return name;
        }
        if (import.name.section(QLatin1Char('.'), -1) == first) {
            const QString candidate = rest.isEmpty() ? import.name : import.name + QLatin1Char('.') + rest;
            if (m_index.contains(candidate)) {
                return candidate;
            }
        }
    }

    if (!package.isEmpty()) {
        const QString candidate = package + QLatin1Char('.') + name;
        if (m_index.contains(candidate)) {
            return candidate;
        }
    }

    for (const ImportDecl& import : imports) {
        if (!import.onDemand) {
            continue;
        }
        const QString candidate = import.name + QLatin1Char('.') + name;
        if (m_index.contains(candidate)) {
            return candidate;
        }
    }

    const QString lang = QStringLiteral("java.lang.") + name;
    if (m_index.contains(lang)) {
        return lang;
    }
    return {};
}

QString Resolver::enclosingTypeFqn(const Context& context, TSNode node) const
{
    QStringList names;
    for (TSNode current = node; !ts_node_is_null(current); current = ts_node_parent(current)) {
        if (!isTypeDeclaration(nodeType(current))) {
            continue;
        }
        const TSNode nameNode = childByField(current, "name");
        if (!ts_node_is_null(nameNode)) {
            names.prepend(context.source.nodeText(nameNode));
        }
    }
    if (!context.packageName.isEmpty()) {
        names.prepend(context.packageName);
    }
    return names.join(QLatin1Char('.'));
}

std::optional<VariableDecl> Resolver::findVariable(const Context& context, TSNode node, const QString& name,
                                                   int offset) const
{
    TSNode scope = node;
    bool typeScope = false;
    for (TSNode current = node; !ts_node_is_null(current); current = ts_node_parent(current)) {
        const QString type = nodeType(current);
        if (type == QStringLiteral("method_declaration") || type == QStringLiteral("constructor_declaration") ||
            type == QStringLiteral("lambda_expression") || type == QStringLiteral("compact_constructor_declaration") ||
            type == QStringLiteral("initializer")) {
            scope = current;
            break;
        }
        if (isTypeDeclaration(type) || type == QStringLiteral("program")) {
            scope = current;
            typeScope = true;
            break;
        }
    }

    std::optional<VariableDecl> best;
    int bestDistance = std::numeric_limits<int>::max();

    const auto consider = [&](const QString& typeName, TSNode nameNode, bool alwaysVisible) {
        if (ts_node_is_null(nameNode) || context.source.nodeText(nameNode) != name) {
            return;
        }
        const int start = int(ts_node_start_byte(nameNode));
        if (!alwaysVisible && start > offset) {
            return;
        }
        const int distance = start <= offset ? offset - start : std::numeric_limits<int>::max() / 2;
        if (!best || distance < bestDistance) {
            best = VariableDecl{typeName, JavaSourceFile::rangeOf(nameNode)};
            bestDistance = distance;
        }
    };

    const auto visit = [&](auto&& self, TSNode current) -> void {
        const QString type = nodeType(current);
        if (type == QStringLiteral("local_variable_declaration") || type == QStringLiteral("field_declaration") ||
            type == QStringLiteral("constant_declaration")) {
            const QString typeName = rawTypeName(context.source.nodeText(childByField(current, "type")));
            const bool alwaysVisible = typeScope && type != QStringLiteral("local_variable_declaration");
            for (uint32_t i = 0; i < ts_node_child_count(current); ++i) {
                const TSNode child = ts_node_child(current, i);
                if (nodeType(child) == QStringLiteral("variable_declarator")) {
                    consider(typeName, childByField(child, "name"), alwaysVisible);
                }
            }
        } else if (type == QStringLiteral("formal_parameter") || type == QStringLiteral("catch_formal_parameter") ||
                   type == QStringLiteral("spread_parameter")) {
            consider(rawTypeName(context.source.nodeText(childByField(current, "type"))), childByField(current, "name"),
                     false);
        } else if (type == QStringLiteral("enhanced_for_statement")) {
            consider(rawTypeName(context.source.nodeText(childByField(current, "type"))), childByField(current, "name"),
                     false);
        }
        for (uint32_t i = 0; i < ts_node_named_child_count(current); ++i) {
            self(self, ts_node_named_child(current, i));
        }
    };
    visit(visit, scope);

    // Fields of the enclosing type stay visible inside methods even though
    // they are declared outside the method scope.
    TSNode typeNode{};
    for (TSNode current = scope; !ts_node_is_null(current); current = ts_node_parent(current)) {
        if (isTypeDeclaration(nodeType(current))) {
            typeNode = current;
            break;
        }
    }
    if (!ts_node_is_null(typeNode) && !ts_node_eq(typeNode, scope)) {
        const TSNode body = childByField(typeNode, "body");
        for (uint32_t i = 0; !ts_node_is_null(body) && i < ts_node_child_count(body); ++i) {
            const TSNode child = ts_node_child(body, i);
            const QString type = nodeType(child);
            if (type != QStringLiteral("field_declaration") && type != QStringLiteral("constant_declaration")) {
                continue;
            }
            const QString typeName = rawTypeName(context.source.nodeText(childByField(child, "type")));
            for (uint32_t d = 0; d < ts_node_child_count(child); ++d) {
                const TSNode declarator = ts_node_child(child, d);
                if (nodeType(declarator) == QStringLiteral("variable_declarator")) {
                    consider(typeName, childByField(declarator, "name"), true);
                }
            }
        }
    }
    return best;
}

QString Resolver::expressionType(const Context& context, TSNode expression, int offset, int depth) const
{
    if (depth > 8 || ts_node_is_null(expression)) {
        return {};
    }

    const QString type = nodeType(expression);
    if (type == QStringLiteral("this")) {
        return enclosingTypeFqn(context, expression);
    }
    if (type == QStringLiteral("identifier")) {
        const QString name = context.source.nodeText(expression);
        if (auto variable = findVariable(context, expression, name, offset)) {
            return resolveTypeName(variable->typeName, context.packageName, context.imports);
        }
        if (auto member = lookupMember(enclosingTypeFqn(context, expression), name, false, 0)) {
            return member->typeName;
        }
        return resolveTypeName(name, context.packageName, context.imports);
    }
    if (type == QStringLiteral("field_access")) {
        const QString base = expressionType(context, childByField(expression, "object"), offset, depth + 1);
        const QString field = context.source.nodeText(childByField(expression, "field"));
        if (auto member = lookupMember(base, field, false, 0)) {
            return member->typeName;
        }
        return {};
    }
    if (type == QStringLiteral("method_invocation")) {
        QString base = expressionType(context, childByField(expression, "object"), offset, depth + 1);
        if (base.isEmpty()) {
            base = enclosingTypeFqn(context, expression);
        }
        const QString method = context.source.nodeText(childByField(expression, "name"));
        if (auto member = lookupMember(base, method, true, 0)) {
            return member->typeName;
        }
        return {};
    }
    if (type == QStringLiteral("object_creation_expression")) {
        return resolveTypeName(context.source.nodeText(childByField(expression, "type")), context.packageName,
                               context.imports);
    }
    if (type == QStringLiteral("parenthesized_expression")) {
        return expressionType(context, ts_node_named_child(expression, 0), offset, depth + 1);
    }
    if (type == QStringLiteral("cast_expression")) {
        return resolveTypeName(context.source.nodeText(childByField(expression, "type")), context.packageName,
                               context.imports);
    }
    if (type == QStringLiteral("array_access")) {
        const QString arrayType = expressionType(context, childByField(expression, "array"), offset, depth + 1);
        return arrayType.endsWith(QStringLiteral("[]")) ? arrayType.left(arrayType.size() - 2) : QString();
    }
    return {};
}

std::optional<Resolver::MemberLookup> Resolver::lookupMember(const QString& typeName, const QString& memberName,
                                                             bool preferMethod, int depth) const
{
    if (depth > 10 || typeName.isEmpty()) {
        return std::nullopt;
    }
    const auto entry = m_index.findType(typeName);
    if (!entry) {
        return std::nullopt;
    }

    QStringList supers;
    QString package;
    QVector<ImportDecl> imports;

    const QString sourceText = entry->hasSource() ? m_index.readSource(*entry) : QString();
    if (!sourceText.isEmpty()) {
        JavaSourceFile source = JavaSourceFile::parse(sourceText);
        package = source.packageName();
        imports = source.imports();
        if (const TypeDecl* type = findTypeDecl(source, entry->fqName)) {
            const MemberDecl* fallback = nullptr;
            for (const MemberDecl& member : type->members) {
                if (member.name != memberName) {
                    continue;
                }
                const bool isMethod = member.kind == DeclKind::Method || member.kind == DeclKind::Constructor;
                if (preferMethod != isMethod) {
                    if (!fallback) {
                        fallback = &member;
                    }
                    continue;
                }
                MemberLookup result;
                result.isMethod = isMethod;
                result.ownerType = entry->fqName;
                result.typeName = isMethod && member.typeName.isEmpty()
                                      ? entry->fqName
                                      : resolveTypeName(member.typeName, package, imports);
                const QString label =
                    entry->fqName + QLatin1Char('#') + member.name + (isMethod ? QStringLiteral("()") : QString());
                result.location =
                    locate(sourceText, sourcePathFor(*entry), sourceEntryFor(*entry), member.nameRange, label);
                return result;
            }
            if (fallback) {
                const bool isMethod = fallback->kind == DeclKind::Method || fallback->kind == DeclKind::Constructor;
                MemberLookup result;
                result.isMethod = isMethod;
                result.ownerType = entry->fqName;
                result.typeName = resolveTypeName(fallback->typeName, package, imports);
                result.location =
                    locate(sourceText, sourcePathFor(*entry), sourceEntryFor(*entry), fallback->nameRange, memberName);
                return result;
            }
            if (auto lombok = lombokMember(*type, memberName)) {
                MemberLookup result;
                result.isMethod = lombok->isMethod;
                result.ownerType = entry->fqName;
                result.typeName = resolveTypeName(lombok->typeName, package, imports);
                result.location = locate(sourceText, sourcePathFor(*entry), sourceEntryFor(*entry), lombok->nameRange,
                                         entry->fqName + QLatin1Char('#') + memberName);
                return result;
            }
            supers = type->supertypes;
        }
    }

    if (!entry->archiveEntry.isEmpty() && !entry->archiveEntryIsSource) {
        const QByteArray bytes = m_index.readArchiveEntry(entry->archivePath, entry->archiveEntry);
        if (auto parsed = parseClassFile(bytes)) {
            const auto matchMethod =
                std::find_if(parsed->methods.cbegin(), parsed->methods.cend(),
                             [&memberName](const MemberInfo& member) { return member.name == memberName; });
            const auto matchField =
                std::find_if(parsed->fields.cbegin(), parsed->fields.cend(),
                             [&memberName](const MemberInfo& member) { return member.name == memberName; });

            const MemberInfo* found = nullptr;
            bool isMethod = false;
            if (preferMethod && matchMethod != parsed->methods.cend()) {
                found = &*matchMethod;
                isMethod = true;
            } else if (!preferMethod && matchField != parsed->fields.cend()) {
                found = &*matchField;
            } else if (matchMethod != parsed->methods.cend()) {
                found = &*matchMethod;
                isMethod = true;
            } else if (matchField != parsed->fields.cend()) {
                found = &*matchField;
            }

            if (found) {
                MemberLookup result;
                result.isMethod = isMethod;
                result.ownerType = entry->fqName;
                result.typeName = isMethod ? typeFromDescriptor(found->descriptor.section(QLatin1Char(')'), 1))
                                           : typeFromDescriptor(found->descriptor);
                result.location.path = entry->archivePath;
                result.location.entry = entry->archiveEntry;
                result.location.label = entry->fqName + QLatin1Char('#') + memberName;
                return result;
            }

            if (!parsed->superName.isEmpty()) {
                supers.append(dottedBinaryName(parsed->superName));
            }
            for (const QString& interfaceName : parsed->interfaces) {
                supers.append(dottedBinaryName(interfaceName));
            }
        }
    }

    for (const QString& super : supers) {
        QString resolved = resolveTypeName(super, package, imports);
        if (resolved.isEmpty() && m_index.contains(super)) {
            resolved = super;
        }
        if (auto result = lookupMember(resolved, memberName, preferMethod, depth + 1)) {
            return result;
        }
    }
    return std::nullopt;
}

Location Resolver::typeLocation(const JavaIndex::TypeEntry& entry) const
{
    if (entry.hasSource()) {
        const QString text = m_index.readSource(entry);
        if (!text.isEmpty()) {
            if (entry.isSourceFile() && entry.nameRange.isValid()) {
                return locate(text, entry.sourcePath, {}, entry.nameRange, entry.fqName);
            }
            JavaSourceFile source = JavaSourceFile::parse(text);
            if (const TypeDecl* type = findTypeDecl(source, entry.fqName)) {
                return locate(text, sourcePathFor(entry), sourceEntryFor(entry), type->nameRange, entry.fqName);
            }
        }
    }

    Location location;
    location.path = entry.archivePath;
    location.entry = entry.archiveEntry;
    location.label = entry.fqName;
    return location;
}

Location Resolver::importLocation(const Context& context, int offset) const
{
    for (const ImportDecl& import : context.imports) {
        if (!import.range.contains(offset)) {
            continue;
        }
        if (import.onDemand) {
            return {};
        }
        if (import.isStatic) {
            const QString typeName = import.name.section(QLatin1Char('.'), 0, -2);
            const QString memberName = import.name.section(QLatin1Char('.'), -1);
            if (auto member = lookupMember(typeName, memberName, false, 0)) {
                return member->location;
            }
            if (auto entry = m_index.findType(typeName)) {
                return typeLocation(*entry);
            }
            return {};
        }
        if (auto entry = m_index.findType(import.name)) {
            return typeLocation(*entry);
        }
        return {};
    }
    return {};
}

std::optional<Resolver::SynthesizedMember> Resolver::lombokMember(const TypeDecl& type, const QString& memberName) const
{
    const bool data = hasAnyAnnotation(type.annotations, {QStringLiteral("Data")});
    const bool value = hasAnyAnnotation(type.annotations, {QStringLiteral("Value")});
    const bool getterForAll = data || value || hasAnyAnnotation(type.annotations, {QStringLiteral("Getter")});
    const bool setterForAll = data || hasAnyAnnotation(type.annotations, {QStringLiteral("Setter")});
    const bool builder = hasAnyAnnotation(type.annotations, {QStringLiteral("Builder")});
    const bool equalsAndHashCode =
        data || value || hasAnyAnnotation(type.annotations, {QStringLiteral("EqualsAndHashCode")});
    const bool toString = data || value || hasAnyAnnotation(type.annotations, {QStringLiteral("ToString")});

    const bool loggerAnnotation = hasAnyAnnotation(
        type.annotations, {QStringLiteral("Slf4j"), QStringLiteral("Log"), QStringLiteral("Log4j"),
                           QStringLiteral("Log4j2"), QStringLiteral("CommonsLog"), QStringLiteral("JBossLog"),
                           QStringLiteral("Flogger"), QStringLiteral("XSlf4j")});
    if (loggerAnnotation && (memberName == QStringLiteral("log") || memberName == QStringLiteral("logger"))) {
        QString loggerType = QStringLiteral("Logger");
        if (hasAnyAnnotation(type.annotations, {QStringLiteral("Slf4j")})) {
            loggerType = QStringLiteral("org.slf4j.Logger");
        } else if (hasAnyAnnotation(type.annotations, {QStringLiteral("Log4j2")})) {
            loggerType = QStringLiteral("org.apache.logging.log4j.Logger");
        } else if (hasAnyAnnotation(type.annotations, {QStringLiteral("Log4j")})) {
            loggerType = QStringLiteral("org.apache.log4j.Logger");
        } else if (hasAnyAnnotation(type.annotations, {QStringLiteral("CommonsLog")})) {
            loggerType = QStringLiteral("org.apache.commons.logging.Log");
        }
        return SynthesizedMember{loggerType, type.nameRange, false};
    }
    if (builder) {
        if (memberName == QStringLiteral("builder")) {
            return SynthesizedMember{type.name + QStringLiteral("Builder"), type.nameRange, true};
        }
        if (memberName == QStringLiteral("build")) {
            return SynthesizedMember{type.name, type.nameRange, true};
        }
    }
    if (memberName == type.name &&
        hasAnyAnnotation(type.annotations, {QStringLiteral("NoArgsConstructor"), QStringLiteral("AllArgsConstructor"),
                                            QStringLiteral("RequiredArgsConstructor"), QStringLiteral("Builder")})) {
        return SynthesizedMember{type.name, type.nameRange, true};
    }
    if (equalsAndHashCode && (memberName == QStringLiteral("equals") || memberName == QStringLiteral("hashCode") ||
                              memberName == QStringLiteral("canEqual"))) {
        return SynthesizedMember{memberName == QStringLiteral("hashCode") ? QStringLiteral("int")
                                                                          : QStringLiteral("boolean"),
                                 type.nameRange, true};
    }
    if (toString && memberName == QStringLiteral("toString")) {
        return SynthesizedMember{QStringLiteral("String"), type.nameRange, true};
    }

    for (const MemberDecl& field : type.members) {
        if (field.kind != DeclKind::Field) {
            continue;
        }
        const bool getter = getterForAll || hasAnyAnnotation(field.annotations, {QStringLiteral("Getter")});
        const bool setter = setterForAll || hasAnyAnnotation(field.annotations, {QStringLiteral("Setter")});
        const bool with = hasAnyAnnotation(field.annotations, {QStringLiteral("With")});
        const bool isBoolean =
            field.typeName == QStringLiteral("boolean") || field.typeName == QStringLiteral("Boolean");
        const QString suffix = capitalize(field.name);
        if (getter && memberName == (isBoolean ? QStringLiteral("is") : QStringLiteral("get")) + suffix) {
            return SynthesizedMember{field.typeName, field.nameRange, true};
        }
        if (setter && memberName == QStringLiteral("set") + suffix) {
            return SynthesizedMember{QStringLiteral("void"), field.nameRange, true};
        }
        if (with && memberName == QStringLiteral("with") + suffix) {
            return SynthesizedMember{type.name, field.nameRange, true};
        }
    }
    return std::nullopt;
}

QString Resolver::typeAt(const Context& context, TSNode identifier, int offset) const
{
    const QString name = context.source.nodeText(identifier);

    bool typeReference = nodeType(identifier) == QStringLiteral("type_identifier");
    for (TSNode current = identifier; !ts_node_is_null(current); current = ts_node_parent(current)) {
        const QString type = nodeType(current);
        if (type == QStringLiteral("scoped_type_identifier") || type == QStringLiteral("marker_annotation") ||
            type == QStringLiteral("annotation") || type == QStringLiteral("class_literal")) {
            typeReference = true;
            break;
        }
        if (type == QStringLiteral("method_invocation") || type == QStringLiteral("field_access") ||
            type == QStringLiteral("variable_declarator") || type == QStringLiteral("formal_parameter") ||
            type == QStringLiteral("class_body") || type == QStringLiteral("interface_body")) {
            break;
        }
    }
    if (typeReference) {
        return resolveTypeName(name, context.packageName, context.imports);
    }

    for (TSNode current = identifier; !ts_node_is_null(current); current = ts_node_parent(current)) {
        const QString type = nodeType(current);
        if (type == QStringLiteral("method_invocation")) {
            if (ts_node_eq(childByField(current, "name"), identifier)) {
                const TSNode object = childByField(current, "object");
                QString receiver = ts_node_is_null(object) ? enclosingTypeFqn(context, current)
                                                           : expressionType(context, object, offset, 0);
                if (receiver.isEmpty()) {
                    receiver = enclosingTypeFqn(context, current);
                }
                if (auto member = lookupMember(receiver, name, true, 0)) {
                    return member->ownerType;
                }
            }
            break;
        }
        if (type == QStringLiteral("field_access")) {
            if (ts_node_eq(childByField(current, "field"), identifier)) {
                const QString receiver = expressionType(context, childByField(current, "object"), offset, 0);
                if (auto member = lookupMember(receiver, name, false, 0)) {
                    return member->ownerType;
                }
            }
            break;
        }
        if (type == QStringLiteral("variable_declarator") || type == QStringLiteral("formal_parameter") ||
            isTypeDeclaration(type)) {
            break;
        }
    }

    if (auto variable = findVariable(context, identifier, name, offset)) {
        return resolveTypeName(variable->typeName, context.packageName, context.imports);
    }
    const QString resolved = resolveTypeName(name, context.packageName, context.imports);
    if (!resolved.isEmpty()) {
        return resolved;
    }
    return enclosingTypeFqn(context, identifier);
}

QVector<Location> Resolver::findImplementations(const QString& path, const QString& text, int line, int character)
{
    JavaSourceFile source = JavaSourceFile::parse(text);
    if (!source.isValid()) {
        return {};
    }
    const Context context{source, path, source.packageName(), source.imports()};
    const int offset = JavaSourceFile::byteOffsetForPosition(text, line, character);
    TSNode identifier = source.nodeAt(offset);
    if (ts_node_is_null(identifier)) {
        return {};
    }
    while (!ts_node_is_null(identifier) && !isIdentifierType(nodeType(identifier))) {
        identifier = ts_node_parent(identifier);
    }
    if (ts_node_is_null(identifier)) {
        return {};
    }

    const QString name = source.nodeText(identifier);

    QString ownerType;
    bool methodTarget = false;
    for (TSNode current = identifier; !ts_node_is_null(current); current = ts_node_parent(current)) {
        const QString type = nodeType(current);
        if (type == QStringLiteral("method_invocation")) {
            if (ts_node_eq(childByField(current, "name"), identifier)) {
                const TSNode object = childByField(current, "object");
                QString receiver = ts_node_is_null(object) ? enclosingTypeFqn(context, current)
                                                           : expressionType(context, object, offset, 0);
                if (receiver.isEmpty()) {
                    receiver = enclosingTypeFqn(context, current);
                }
                if (auto member = lookupMember(receiver, name, true, 0)) {
                    ownerType = member->ownerType;
                    methodTarget = true;
                }
            }
            break;
        }
        if (type == QStringLiteral("field_access")) {
            if (ts_node_eq(childByField(current, "field"), identifier)) {
                const QString receiver = expressionType(context, childByField(current, "object"), offset, 0);
                if (auto member = lookupMember(receiver, name, false, 0)) {
                    ownerType = member->ownerType;
                }
            }
            break;
        }
        if (type == QStringLiteral("variable_declarator") || type == QStringLiteral("formal_parameter") ||
            isTypeDeclaration(type)) {
            break;
        }
    }
    if (ownerType.isEmpty()) {
        if (auto member = lookupMember(enclosingTypeFqn(context, identifier), name, false, 0)) {
            ownerType = member->ownerType;
            methodTarget = member->isMethod;
        }
    }

    QVector<Location> locations;
    if (methodTarget && !ownerType.isEmpty()) {
        // Concrete overrides in subtypes are more useful than the type that
        // declares the abstract method.
        QStringList candidates{ownerType};
        for (const JavaIndex::TypeEntry& entry : m_index.allSubtypes(ownerType)) {
            candidates.append(entry.fqName);
        }
        for (const QString& candidate : candidates) {
            if (candidate == ownerType) {
                continue;
            }
            const auto entry = m_index.findType(candidate);
            if (!entry) {
                continue;
            }
            const QString sourceText = m_index.readSource(*entry);
            if (!sourceText.isEmpty()) {
                JavaSourceFile sourceFile = JavaSourceFile::parse(sourceText);
                if (const TypeDecl* type = findTypeDecl(sourceFile, entry->fqName)) {
                    for (const MemberDecl& member : type->members) {
                        if (member.kind != DeclKind::Method || member.name != name) {
                            continue;
                        }
                        locations.append(locate(sourceText, sourcePathFor(*entry), sourceEntryFor(*entry),
                                                member.nameRange,
                                                entry->fqName + QLatin1Char('#') + name + QStringLiteral("()")));
                    }
                }
            } else if (!entry->archiveEntry.isEmpty() && !entry->archiveEntryIsSource) {
                const auto parsed = parseClassFile(m_index.readArchiveEntry(entry->archivePath, entry->archiveEntry));
                if (parsed) {
                    for (const MemberInfo& method : parsed->methods) {
                        if (method.name != name) {
                            continue;
                        }
                        Location location;
                        location.path = entry->archivePath;
                        location.entry = entry->archiveEntry;
                        location.label = entry->fqName + QLatin1Char('#') + name + QStringLiteral("()");
                        locations.append(location);
                        break;
                    }
                }
            }
        }
    }

    if (locations.isEmpty()) {
        const QString typeName = typeAt(context, identifier, offset);
        if (typeName.isEmpty()) {
            return {};
        }
        for (const JavaIndex::TypeEntry& entry : m_index.allSubtypes(typeName)) {
            const Location location = typeLocation(entry);
            if (location.isValid()) {
                locations.append(location);
            }
        }
    }
    return locations;
}

QVector<Location> Resolver::findSpringBeans(const QString& path, const QString& text, int line, int character)
{
    JavaSourceFile source = JavaSourceFile::parse(text);
    if (!source.isValid()) {
        return {};
    }
    const Context context{source, path, source.packageName(), source.imports()};
    const int offset = JavaSourceFile::byteOffsetForPosition(text, line, character);
    const TSNode node = source.nodeAt(offset);
    if (ts_node_is_null(node)) {
        return {};
    }

    QString typeName;
    for (TSNode current = node; !ts_node_is_null(current); current = ts_node_parent(current)) {
        const QString type = nodeType(current);
        if (type == QStringLiteral("field_declaration") || type == QStringLiteral("local_variable_declaration") ||
            type == QStringLiteral("formal_parameter")) {
            typeName =
                resolveTypeName(source.nodeText(childByField(current, "type")), context.packageName, context.imports);
            break;
        }
        if (type == QStringLiteral("method_declaration") || isTypeDeclaration(type)) {
            break;
        }
    }
    if (typeName.isEmpty()) {
        TSNode identifier = node;
        while (!ts_node_is_null(identifier) && !isIdentifierType(nodeType(identifier))) {
            identifier = ts_node_parent(identifier);
        }
        if (!ts_node_is_null(identifier)) {
            typeName = typeAt(context, identifier, offset);
        }
    }
    if (typeName.isEmpty()) {
        return {};
    }

    QVector<Location> locations;
    QSet<QString> seen;
    QVector<JavaIndex::TypeEntry> candidates = m_index.allSubtypes(typeName);
    if (auto self = m_index.findType(typeName)) {
        candidates.prepend(*self);
    }
    for (const JavaIndex::TypeEntry& entry : candidates) {
        if (seen.contains(entry.fqName)) {
            continue;
        }
        if (!hasAnyAnnotation(entry.annotations, {QStringLiteral("Component"), QStringLiteral("Service"),
                                                  QStringLiteral("Repository"), QStringLiteral("Controller"),
                                                  QStringLiteral("RestController"), QStringLiteral("Configuration")})) {
            continue;
        }
        seen.insert(entry.fqName);
        const Location location = typeLocation(entry);
        if (location.isValid()) {
            locations.append(location);
        }
    }

    for (const JavaIndex::TypeEntry& entry : m_index.sourceEntries()) {
        const QString sourceText = m_index.readSource(entry);
        if (sourceText.isEmpty() || !sourceText.contains(QStringLiteral("@Bean"))) {
            continue;
        }
        JavaSourceFile beanSource = JavaSourceFile::parse(sourceText);
        if (!beanSource.isValid()) {
            continue;
        }
        const auto visit = [&](auto&& self, const TypeDecl& type) -> void {
            for (const MemberDecl& member : type.members) {
                if (member.kind != DeclKind::Method ||
                    !hasAnyAnnotation(member.annotations, {QStringLiteral("Bean")})) {
                    continue;
                }
                const QString returnType =
                    resolveTypeName(member.typeName, beanSource.packageName(), beanSource.imports());
                if (returnType != typeName) {
                    continue;
                }
                const Location location = locate(sourceText, entry.sourcePath, {}, member.nameRange,
                                                 type.name + QLatin1Char('#') + member.name);
                if (location.isValid()) {
                    locations.append(location);
                }
            }
            for (const TypeDecl& nested : type.nestedTypes) {
                self(self, nested);
            }
        };
        for (const TypeDecl& type : beanSource.types()) {
            visit(visit, type);
        }
    }
    return locations;
}

QVector<Location> Resolver::findReferences(const QString& path, const QString& text, int line, int character)
{
    JavaSourceFile source = JavaSourceFile::parse(text);
    if (!source.isValid()) {
        return {};
    }
    const Context context{source, path, source.packageName(), source.imports()};
    const int offset = JavaSourceFile::byteOffsetForPosition(text, line, character);
    const TSNode node = source.nodeAt(offset);
    if (ts_node_is_null(node)) {
        return {};
    }
    TSNode identifier = node;
    while (!ts_node_is_null(identifier) && !isIdentifierType(nodeType(identifier))) {
        identifier = ts_node_parent(identifier);
    }
    if (ts_node_is_null(identifier)) {
        return {};
    }
    const QString name = source.nodeText(identifier);

    enum class Kind
    {
        Type,
        Method,
        Field,
    };
    Kind kind = Kind::Type;
    QString ownerType;
    QString targetType;

    bool typeReference = nodeType(identifier) == QStringLiteral("type_identifier");
    for (TSNode current = identifier; !ts_node_is_null(current); current = ts_node_parent(current)) {
        const QString type = nodeType(current);
        if (type == QStringLiteral("scoped_type_identifier") || type == QStringLiteral("marker_annotation") ||
            type == QStringLiteral("annotation") || type == QStringLiteral("class_literal")) {
            typeReference = true;
            break;
        }
        if (type == QStringLiteral("method_invocation") || type == QStringLiteral("field_access") ||
            type == QStringLiteral("variable_declarator") || type == QStringLiteral("formal_parameter") ||
            type == QStringLiteral("class_body") || type == QStringLiteral("interface_body")) {
            break;
        }
    }
    if (typeReference) {
        targetType = resolveTypeName(name, context.packageName, context.imports);
    }

    if (targetType.isEmpty()) {
        bool memberFound = false;
        for (TSNode current = identifier; !ts_node_is_null(current); current = ts_node_parent(current)) {
            const QString type = nodeType(current);
            if (type == QStringLiteral("method_invocation")) {
                if (ts_node_eq(childByField(current, "name"), identifier)) {
                    const TSNode object = childByField(current, "object");
                    QString receiver = ts_node_is_null(object) ? enclosingTypeFqn(context, current)
                                                               : expressionType(context, object, offset, 0);
                    if (receiver.isEmpty()) {
                        receiver = enclosingTypeFqn(context, current);
                    }
                    if (auto member = lookupMember(receiver, name, true, 0)) {
                        ownerType = member->ownerType;
                        kind = Kind::Method;
                        memberFound = true;
                    }
                }
                break;
            }
            if (type == QStringLiteral("field_access")) {
                if (ts_node_eq(childByField(current, "field"), identifier)) {
                    const QString receiver = expressionType(context, childByField(current, "object"), offset, 0);
                    if (auto member = lookupMember(receiver, name, false, 0)) {
                        ownerType = member->ownerType;
                        kind = Kind::Field;
                        memberFound = true;
                    }
                }
                break;
            }
            if (type == QStringLiteral("variable_declarator") || type == QStringLiteral("formal_parameter") ||
                isTypeDeclaration(type)) {
                break;
            }
        }
        if (!memberFound) {
            if (auto member = lookupMember(enclosingTypeFqn(context, identifier), name, false, 0)) {
                ownerType = member->ownerType;
                kind = member->isMethod ? Kind::Method : Kind::Field;
                memberFound = true;
            }
        }
        if (!memberFound) {
            return {};
        }
    }

    QSet<QString> subtypeSet;
    if (kind != Kind::Type) {
        for (const JavaIndex::TypeEntry& entry : m_index.allSubtypes(ownerType)) {
            subtypeSet.insert(entry.fqName);
        }
    }
    const auto matchesOwner = [&](const QString& candidate) {
        return !candidate.isEmpty() && (candidate == ownerType || subtypeSet.contains(candidate));
    };

    QVector<Location> locations;
    QSet<QString> seen;
    const auto addLocation = [&](const Context& scanContext, const QString& scanText, TSNode targetNode) {
        const TextRange range = JavaSourceFile::rangeOf(targetNode);
        const QString key = scanContext.path + QLatin1Char(':') + QString::number(range.startLine) + QLatin1Char(':') +
                            QString::number(range.startColumn);
        if (seen.contains(key)) {
            return;
        }
        seen.insert(key);
        locations.append(locate(scanText, scanContext.path, {}, range, name));
    };

    const auto scan = [&](const QString& scanPath, const QString& scanText) {
        JavaSourceFile scanSource = JavaSourceFile::parse(scanText);
        if (!scanSource.isValid()) {
            return;
        }
        const Context scanContext{scanSource, scanPath, scanSource.packageName(), scanSource.imports()};
        const auto visit = [&](auto&& self, TSNode current) -> void {
            const QString type = nodeType(current);
            if (kind == Kind::Method && type == QStringLiteral("method_invocation")) {
                const TSNode nameNode = childByField(current, "name");
                if (!ts_node_is_null(nameNode) && scanContext.source.nodeText(nameNode) == name) {
                    const TSNode object = childByField(current, "object");
                    const int nameOffset = int(ts_node_start_byte(nameNode));
                    QString receiver = ts_node_is_null(object) ? enclosingTypeFqn(scanContext, current)
                                                               : expressionType(scanContext, object, nameOffset, 0);
                    if (receiver.isEmpty()) {
                        receiver = enclosingTypeFqn(scanContext, current);
                    }
                    if (matchesOwner(receiver)) {
                        addLocation(scanContext, scanText, nameNode);
                    }
                }
            } else if (kind == Kind::Method && type == QStringLiteral("method_reference")) {
                const QString referenceText = scanContext.source.nodeText(current);
                if (referenceText.section(QStringLiteral("::"), 1) == name) {
                    const QString receiver = resolveTypeName(referenceText.section(QStringLiteral("::"), 0, 0),
                                                             scanContext.packageName, scanContext.imports);
                    if (matchesOwner(receiver)) {
                        addLocation(scanContext, scanText, current);
                    }
                }
            } else if (kind == Kind::Field && type == QStringLiteral("field_access")) {
                const TSNode fieldNode = childByField(current, "field");
                if (!ts_node_is_null(fieldNode) && scanContext.source.nodeText(fieldNode) == name) {
                    const QString receiver = expressionType(scanContext, childByField(current, "object"),
                                                            int(ts_node_start_byte(fieldNode)), 0);
                    if (matchesOwner(receiver)) {
                        addLocation(scanContext, scanText, fieldNode);
                    }
                }
            } else if (kind == Kind::Type) {
                if (type == QStringLiteral("type_identifier") || type == QStringLiteral("scoped_type_identifier")) {
                    const QString resolved = resolveTypeName(scanContext.source.nodeText(current),
                                                             scanContext.packageName, scanContext.imports);
                    if (resolved == targetType) {
                        addLocation(scanContext, scanText, current);
                    }
                    if (type == QStringLiteral("scoped_type_identifier")) {
                        return;
                    }
                } else if (type == QStringLiteral("import_declaration")) {
                    QString importText = scanContext.source.nodeText(current).trimmed();
                    importText.remove(0, int(std::strlen("import")));
                    importText = importText.trimmed();
                    if (importText.startsWith(QStringLiteral("static "))) {
                        importText.remove(0, int(std::strlen("static ")));
                        importText = importText.trimmed();
                    }
                    if (importText.endsWith(QLatin1Char(';'))) {
                        importText.chop(1);
                    }
                    if (importText.trimmed() == targetType) {
                        addLocation(scanContext, scanText, current);
                    }
                }
            }
            for (uint32_t i = 0; i < ts_node_named_child_count(current); ++i) {
                self(self, ts_node_named_child(current, i));
            }
        };
        visit(visit, scanSource.rootNode());
    };

    scan(path, text);
    for (const JavaIndex::TypeEntry& entry : m_index.sourceEntries()) {
        if (entry.sourcePath == path) {
            continue;
        }
        scan(entry.sourcePath, m_index.readSource(entry));
    }

    std::sort(locations.begin(), locations.end(), [](const Location& left, const Location& right) {
        if (left.path != right.path) {
            return left.path < right.path;
        }
        return left.line < right.line;
    });
    return locations;
}

Location Resolver::findDefinition(const QString& path, const QString& text, int line, int character)
{
    JavaSourceFile source = JavaSourceFile::parse(text);
    if (!source.isValid()) {
        return {};
    }
    const Context context{source, path, source.packageName(), source.imports()};
    const int offset = JavaSourceFile::byteOffsetForPosition(text, line, character);
    const TSNode node = source.nodeAt(offset);
    if (ts_node_is_null(node)) {
        return {};
    }

    for (TSNode current = node; !ts_node_is_null(current); current = ts_node_parent(current)) {
        const QString type = nodeType(current);
        if (type == QStringLiteral("line_comment") || type == QStringLiteral("block_comment") ||
            type == QStringLiteral("string_literal") || type == QStringLiteral("character_literal")) {
            return {};
        }
        if (type == QStringLiteral("import_declaration")) {
            return importLocation(context, offset);
        }
        if (type == QStringLiteral("package_declaration") || type == QStringLiteral("program")) {
            break;
        }
    }

    TSNode identifier = node;
    while (!ts_node_is_null(identifier) && !isIdentifierType(nodeType(identifier))) {
        identifier = ts_node_parent(identifier);
    }
    if (ts_node_is_null(identifier)) {
        return {};
    }
    const QString name = source.nodeText(identifier);

    bool typeReference = nodeType(identifier) == QStringLiteral("type_identifier");
    for (TSNode current = identifier; !ts_node_is_null(current); current = ts_node_parent(current)) {
        const QString type = nodeType(current);
        if (type == QStringLiteral("scoped_type_identifier") || type == QStringLiteral("marker_annotation") ||
            type == QStringLiteral("annotation") || type == QStringLiteral("class_literal")) {
            typeReference = true;
            break;
        }
        if (type == QStringLiteral("method_invocation") || type == QStringLiteral("field_access") ||
            type == QStringLiteral("variable_declarator") || type == QStringLiteral("formal_parameter") ||
            type == QStringLiteral("class_body") || type == QStringLiteral("interface_body")) {
            break;
        }
    }
    if (typeReference) {
        const QString resolved = resolveTypeName(name, context.packageName, context.imports);
        if (auto entry = m_index.findType(resolved)) {
            return typeLocation(*entry);
        }
        return {};
    }

    for (TSNode current = identifier; !ts_node_is_null(current); current = ts_node_parent(current)) {
        const QString type = nodeType(current);
        if (type == QStringLiteral("method_invocation")) {
            if (ts_node_eq(childByField(current, "name"), identifier)) {
                const TSNode object = childByField(current, "object");
                QString receiver = ts_node_is_null(object) ? enclosingTypeFqn(context, current)
                                                           : expressionType(context, object, offset, 0);
                if (receiver.isEmpty()) {
                    receiver = enclosingTypeFqn(context, current);
                }
                if (auto member = lookupMember(receiver, name, true, 0)) {
                    return member->location;
                }
            }
            break;
        }
        if (type == QStringLiteral("field_access")) {
            if (ts_node_eq(childByField(current, "field"), identifier)) {
                const QString receiver = expressionType(context, childByField(current, "object"), offset, 0);
                if (auto member = lookupMember(receiver, name, false, 0)) {
                    return member->location;
                }
            }
            break;
        }
        if (type == QStringLiteral("variable_declarator") || type == QStringLiteral("formal_parameter") ||
            isTypeDeclaration(type)) {
            break;
        }
    }

    if (auto variable = findVariable(context, identifier, name, offset)) {
        return locate(text, path, {}, variable->nameRange, name);
    }
    if (auto member = lookupMember(enclosingTypeFqn(context, identifier), name, false, 0)) {
        return member->location;
    }
    const QString resolved = resolveTypeName(name, context.packageName, context.imports);
    if (auto entry = m_index.findType(resolved)) {
        return typeLocation(*entry);
    }
    return {};
}

} // namespace

JavaNavigator::JavaNavigator(const JavaIndex* index) : m_index(index) {}

Location JavaNavigator::findDefinition(const QString& path, const QString& text, int line, int character) const
{
    if (!m_index) {
        return {};
    }
    Resolver resolver(*m_index);
    return resolver.findDefinition(path, text, line, character);
}

QVector<Location> JavaNavigator::findImplementations(const QString& path, const QString& text, int line,
                                                     int character) const
{
    if (!m_index) {
        return {};
    }
    Resolver resolver(*m_index);
    return resolver.findImplementations(path, text, line, character);
}

QVector<Location> JavaNavigator::findSpringBeans(const QString& path, const QString& text, int line,
                                                 int character) const
{
    if (!m_index) {
        return {};
    }
    Resolver resolver(*m_index);
    return resolver.findSpringBeans(path, text, line, character);
}

QVector<Location> JavaNavigator::findReferences(const QString& path, const QString& text, int line, int character) const
{
    if (!m_index) {
        return {};
    }
    Resolver resolver(*m_index);
    return resolver.findReferences(path, text, line, character);
}

QVector<Location> JavaNavigator::findNavigationTargets(const QString& path, const QString& text, int line,
                                                       int character) const
{
    QVector<Location> locations;
    const auto add = [&](const Location& location) {
        if (!location.isValid() || (location.path == path && location.line == line)) {
            return;
        }
        for (const Location& existing : locations) {
            if (existing.path == location.path && existing.entry == location.entry && existing.line == location.line &&
                existing.column == location.column) {
                return;
            }
        }
        locations.append(location);
    };

    add(findDefinition(path, text, line, character));
    for (const Location& implementation : findImplementations(path, text, line, character)) {
        add(implementation);
    }
    for (const Location& reference : findReferences(path, text, line, character)) {
        add(reference);
    }
    return locations;
}

} // namespace loom::java
