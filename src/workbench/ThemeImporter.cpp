// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/ThemeImporter.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QXmlStreamReader>

namespace loom {

namespace {

QColor parseColor(const QString& raw)
{
    QString value = raw.trimmed();
    if (value.isEmpty()) {
        return {};
    }
    if (value.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
        value = QLatin1Char('#') + value.mid(2);
    } else if (!value.startsWith(QLatin1Char('#'))) {
        value.prepend(QLatin1Char('#'));
    }
    // IntelliJ writes RRGGBB. JSON schemes sometimes append an alpha byte.
    if (value.size() == 9) {
        value = value.left(7);
    }
    const QColor color(value);
    return color.isValid() ? color : QColor();
}

void mapUiColor(const QString& name, const QString& value, QHash<QString, QColor>& out)
{
    const QColor color = parseColor(value);
    if (!color.isValid()) {
        return;
    }

    static const QHash<QString, QString> mapping{
        {QStringLiteral("CARET_ROW_COLOR"), QStringLiteral("editorCurrentLine")},
        {QStringLiteral("SELECTION_BACKGROUND"), QStringLiteral("selection")},
        {QStringLiteral("SELECTED_TEXT_BACKGROUND"), QStringLiteral("selection")},
        {QStringLiteral("SELECTION_FOREGROUND"), QStringLiteral("text")},
        {QStringLiteral("LINE_NUMBERS_COLOR"), QStringLiteral("textGutter")},
        {QStringLiteral("GUTTER_BACKGROUND"), QStringLiteral("editorGutter")},
        {QStringLiteral("CONSOLE_BACKGROUND_KEY"), QStringLiteral("terminal.background")},
        {QStringLiteral("TEARLINE_COLOR"), QStringLiteral("border")},
        {QStringLiteral("WHITESPACES"), QStringLiteral("textFaint")},
        {QStringLiteral("FOLDED_TEXT_BORDER_COLOR"), QStringLiteral("border")},
        {QStringLiteral("INDENT_GUIDE"), QStringLiteral("border")},
        {QStringLiteral("RIGHT_MARGIN_COLOR"), QStringLiteral("border")},
        {QStringLiteral("NOTIFICATION_BACKGROUND"), QStringLiteral("elevated")},
        {QStringLiteral("TOOLTIP_BACKGROUND"), QStringLiteral("elevated")},
    };

    const QString key = mapping.value(name);
    if (!key.isEmpty()) {
        out.insert(key, color);
    }
}

void mapAttributeColor(const QString& attribute, const QString& kind, const QString& value, QHash<QString, QColor>& out)
{
    const QColor color = parseColor(value);
    if (!color.isValid()) {
        return;
    }

    if (attribute.startsWith(QStringLiteral("DIFF_")) && kind == QStringLiteral("BACKGROUND")) {
        static const QHash<QString, QString> diffMapping{
            {QStringLiteral("DIFF_INSERTED"), QStringLiteral("diffAdded")},
            {QStringLiteral("DIFF_DELETED"), QStringLiteral("diffDeleted")},
            {QStringLiteral("DIFF_MODIFIED"), QStringLiteral("diffModified")},
            {QStringLiteral("DIFF_CONFLICT"), QStringLiteral("diffConflict")},
        };
        const QString key = diffMapping.value(attribute);
        if (!key.isEmpty()) {
            out.insert(key, color);
        }
        return;
    }

    if (kind != QStringLiteral("FOREGROUND")) {
        return;
    }

    static const QHash<QString, QString> mapping{
        {QStringLiteral("DEFAULT_KEYWORD"), QStringLiteral("syntax.keyword")},
        {QStringLiteral("DEFAULT_STRING"), QStringLiteral("syntax.string")},
        {QStringLiteral("DEFAULT_LINE_COMMENT"), QStringLiteral("syntax.comment")},
        {QStringLiteral("DEFAULT_BLOCK_COMMENT"), QStringLiteral("syntax.comment")},
        {QStringLiteral("DEFAULT_DOC_COMMENT"), QStringLiteral("syntax.docComment")},
        {QStringLiteral("DEFAULT_NUMBER"), QStringLiteral("syntax.number")},
        {QStringLiteral("DEFAULT_CLASS_NAME"), QStringLiteral("syntax.className")},
        {QStringLiteral("DEFAULT_CLASS_REFERENCE"), QStringLiteral("syntax.className")},
        {QStringLiteral("DEFAULT_FUNCTION_DECLARATION"), QStringLiteral("syntax.function")},
        {QStringLiteral("DEFAULT_FUNCTION_CALL"), QStringLiteral("syntax.functionCall")},
        {QStringLiteral("DEFAULT_OPERATION_SIGN"), QStringLiteral("syntax.operator")},
        {QStringLiteral("DEFAULT_BRACES"), QStringLiteral("syntax.punctuation")},
        {QStringLiteral("DEFAULT_BRACKETS"), QStringLiteral("syntax.punctuation")},
        {QStringLiteral("DEFAULT_PARENTHESES"), QStringLiteral("syntax.punctuation")},
        {QStringLiteral("DEFAULT_SEMICOLON"), QStringLiteral("syntax.punctuation")},
        {QStringLiteral("DEFAULT_DOT"), QStringLiteral("syntax.punctuation")},
        {QStringLiteral("DEFAULT_COMMA"), QStringLiteral("syntax.punctuation")},
        {QStringLiteral("DEFAULT_IDENTIFIER"), QStringLiteral("syntax.variable")},
        {QStringLiteral("DEFAULT_CONSTANT"), QStringLiteral("syntax.constant")},
        {QStringLiteral("DEFAULT_INVALID"), QStringLiteral("syntax.invalid")},
        {QStringLiteral("DEFAULT_TAG"), QStringLiteral("syntax.tag")},
        {QStringLiteral("DEFAULT_ATTRIBUTE"), QStringLiteral("syntax.attribute")},
        {QStringLiteral("DEFAULT_PARAMETER"), QStringLiteral("syntax.parameter")},
        {QStringLiteral("DEFAULT_INSTANCE_FIELD"), QStringLiteral("syntax.property")},
        {QStringLiteral("DEFAULT_STATIC_FIELD"), QStringLiteral("syntax.property")},
        {QStringLiteral("DEFAULT_LOCAL_VARIABLE"), QStringLiteral("syntax.variable")},
        {QStringLiteral("DEFAULT_GLOBAL_VARIABLE"), QStringLiteral("syntax.global")},
        {QStringLiteral("DEFAULT_PREDEFINED_SYMBOL"), QStringLiteral("syntax.predefined")},
        {QStringLiteral("DEFAULT_LABEL"), QStringLiteral("syntax.label")},
        {QStringLiteral("DEFAULT_PACKAGE"), QStringLiteral("syntax.namespace")},
        {QStringLiteral("DEFAULT_ANNOTATION"), QStringLiteral("syntax.annotation")},
        {QStringLiteral("DEFAULT_DECORATOR"), QStringLiteral("syntax.decorator")},
        {QStringLiteral("DEFAULT_ESCAPE"), QStringLiteral("syntax.escape")},
        {QStringLiteral("DEFAULT_REGEXP"), QStringLiteral("syntax.regexp")},
        {QStringLiteral("DEFAULT_TODO"), QStringLiteral("syntax.todo")},
    };

    const QString key = mapping.value(attribute);
    if (!key.isEmpty()) {
        out.insert(key, color);
        return;
    }

    // Console ANSI attributes: CONSOLE_RED_OUTPUT, CONSOLE_BRIGHT_RED_OUTPUT, ...
    if (attribute.startsWith(QStringLiteral("CONSOLE_"))) {
        QString ansiName = attribute.mid(8);
        ansiName.remove(QStringLiteral("_OUTPUT"));
        ansiName = ansiName.toLower();
        ansiName.replace(QLatin1Char('_'), QLatin1Char(' '));
        const bool bright = ansiName.startsWith(QStringLiteral("bright "));
        if (bright) {
            ansiName = ansiName.mid(7);
        }
        const QStringList names{QStringLiteral("black"),  QStringLiteral("red"),  QStringLiteral("green"),
                                QStringLiteral("yellow"), QStringLiteral("blue"), QStringLiteral("magenta"),
                                QStringLiteral("cyan"),   QStringLiteral("white")};
        if (names.contains(ansiName)) {
            QString ansiKey = QStringLiteral("ansi.");
            if (bright) {
                ansiKey += QStringLiteral("bright") + ansiName.at(0).toUpper() + ansiName.mid(1);
            } else {
                ansiKey += ansiName;
            }
            out.insert(ansiKey, color);
        }
    }
}

ImportedTheme fromXml(const QByteArray& data, QString* error)
{
    ImportedTheme result;
    result.format = QStringLiteral("icls");

    QXmlStreamReader xml(data);
    bool inColors = false;
    bool inAttributes = false;
    bool inValue = false;
    QString currentAttribute;

    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.hasError()) {
            if (error) {
                *error = xml.errorString();
            }
            return result;
        }

        if (xml.isStartElement()) {
            const QString name = xml.name().toString();
            if (name == QStringLiteral("scheme")) {
                result.name = xml.attributes().value(QStringLiteral("name")).toString();
                result.parentScheme = xml.attributes().value(QStringLiteral("parent_scheme")).toString();
            } else if (name == QStringLiteral("colors")) {
                inColors = true;
            } else if (name == QStringLiteral("attributes")) {
                inAttributes = true;
            } else if (name == QStringLiteral("value")) {
                inValue = true;
            } else if (name == QStringLiteral("option")) {
                const QString optionName = xml.attributes().value(QStringLiteral("name")).toString();
                const QString value = xml.attributes().value(QStringLiteral("value")).toString();
                if (inAttributes) {
                    if (inValue) {
                        mapAttributeColor(currentAttribute, optionName, value, result.overrides);
                    } else if (!optionName.isEmpty() && value.isEmpty()) {
                        currentAttribute = optionName;
                    }
                } else if (inColors) {
                    mapUiColor(optionName, value, result.overrides);
                }
            }
        } else if (xml.isEndElement()) {
            const QString name = xml.name().toString();
            if (name == QStringLiteral("colors")) {
                inColors = false;
            } else if (name == QStringLiteral("attributes")) {
                inAttributes = false;
            } else if (name == QStringLiteral("value")) {
                inValue = false;
                currentAttribute.clear();
            }
        }
    }

    return result;
}

ImportedTheme fromJson(const QByteArray& data, QString* error)
{
    ImportedTheme result;
    result.format = QStringLiteral("json");

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = parseError.errorString();
        }
        return result;
    }

    const QJsonObject root = document.object();
    result.name = root.value(QStringLiteral("name")).toString();
    const QJsonObject colors = root.value(QStringLiteral("colors")).toObject();

    static const QHash<QString, QString> mapping{
        {QStringLiteral("Editor.background"), QStringLiteral("editorBackground")},
        {QStringLiteral("Editor.foreground"), QStringLiteral("editorText")},
        {QStringLiteral("Editor.lineHighlightBackground"), QStringLiteral("editorCurrentLine")},
        {QStringLiteral("Editor.selectionBackground"), QStringLiteral("selection")},
        {QStringLiteral("EditorGutter.background"), QStringLiteral("editorGutter")},
        {QStringLiteral("EditorLineNumber.foreground"), QStringLiteral("textGutter")},
        {QStringLiteral("Terminal.background"), QStringLiteral("terminal.background")},
        {QStringLiteral("Terminal.foreground"), QStringLiteral("terminal.foreground")},
        {QStringLiteral("StatusBar.background"), QStringLiteral("statusBar")},
        {QStringLiteral("StatusBar.foreground"), QStringLiteral("statusBarText")},
        {QStringLiteral("StatusBar.borderColor"), QStringLiteral("statusBarBorder")},
        {QStringLiteral("Diff.inserted"), QStringLiteral("diffAdded")},
        {QStringLiteral("Diff.deleted"), QStringLiteral("diffDeleted")},
        {QStringLiteral("Diff.modified"), QStringLiteral("diffModified")},
        {QStringLiteral("Diff.conflict"), QStringLiteral("diffConflict")},
    };

    static const QStringList ansiNames{
        QStringLiteral("black"), QStringLiteral("red"),     QStringLiteral("green"), QStringLiteral("yellow"),
        QStringLiteral("blue"),  QStringLiteral("magenta"), QStringLiteral("cyan"),  QStringLiteral("white"),
    };

    for (auto it = colors.begin(); it != colors.end(); ++it) {
        const QColor color = parseColor(it.value().toString());
        if (!color.isValid()) {
            continue;
        }
        const QString key = mapping.value(it.key());
        if (!key.isEmpty()) {
            result.overrides.insert(key, color);
            continue;
        }
        if (it.key().startsWith(QStringLiteral("Terminal.ansiColor."))) {
            const QString name = it.key().mid(19).toLower();
            const bool bright = name.startsWith(QStringLiteral("bright"));
            QString base = bright ? name.mid(6) : name;
            base.remove(QLatin1Char(' '));
            const int index = ansiNames.indexOf(base);
            if (index >= 0) {
                QString ansiKey = QStringLiteral("ansi.");
                if (bright) {
                    ansiKey +=
                        QStringLiteral("bright") + ansiNames.at(index).at(0).toUpper() + ansiNames.at(index).mid(1);
                } else {
                    ansiKey += ansiNames.at(index);
                }
                result.overrides.insert(ansiKey, color);
            }
        }
    }

    return result;
}

} // namespace

ImportedTheme ThemeImporter::fromFile(const QString& path, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return {};
    }

    const QFileInfo info(path);
    QString hint = info.suffix().toLower();
    ImportedTheme result = fromData(file.readAll(), hint, error);
    if (result.name.isEmpty()) {
        result.name = info.completeBaseName();
    }
    return result;
}

ImportedTheme ThemeImporter::fromData(const QByteArray& data, const QString& formatHint, QString* error)
{
    const QString hint = formatHint.toLower();
    const QByteArray trimmed = data.trimmed();
    if (hint == QStringLiteral("json") || hint == QStringLiteral("theme") || trimmed.startsWith('{')) {
        return fromJson(data, error);
    }
    return fromXml(data, error);
}

} // namespace loom
