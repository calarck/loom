// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/IconRegistry.h"

#include "workbench/Theme.h"

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace loom {

namespace {

struct FileTypeStyle
{
    QString label;
    QColor color;
};

FileTypeStyle fileTypeStyle(const QString& path)
{
    const QFileInfo info(path);
    const QString fileName = info.fileName().toLower();
    const QString extension = info.suffix().toLower();

    static const QHash<QString, FileTypeStyle> byName{
        {QStringLiteral("cmakelists.txt"), {QStringLiteral("CM"), QColor(QStringLiteral("#064f8c"))}},
        {QStringLiteral("dockerfile"), {QStringLiteral("DK"), QColor(QStringLiteral("#2496ed"))}},
        {QStringLiteral("makefile"), {QStringLiteral("MK"), QColor(QStringLiteral("#6d8086"))}},
        {QStringLiteral(".gitignore"), {QStringLiteral("GI"), QColor(QStringLiteral("#f54d27"))}},
        {QStringLiteral(".gitattributes"), {QStringLiteral("GA"), QColor(QStringLiteral("#f54d27"))}},
        {QStringLiteral("license"), {QStringLiteral("L"), QColor(QStringLiteral("#8c8f95"))}},
        {QStringLiteral("readme.md"), {QStringLiteral("MD"), QColor(QStringLiteral("#6c707e"))}},
    };
    if (byName.contains(fileName)) {
        return byName.value(fileName);
    }

    static const QHash<QString, FileTypeStyle> byExtension{
        {QStringLiteral("py"), {QStringLiteral("PY"), QColor(QStringLiteral("#3572a5"))}},
        {QStringLiteral("pyi"), {QStringLiteral("PY"), QColor(QStringLiteral("#3572a5"))}},
        {QStringLiteral("pyw"), {QStringLiteral("PY"), QColor(QStringLiteral("#3572a5"))}},
        {QStringLiteral("json"), {QStringLiteral("{}"), QColor(QStringLiteral("#a89b12"))}},
        {QStringLiteral("jsonc"), {QStringLiteral("{}"), QColor(QStringLiteral("#a89b12"))}},
        {QStringLiteral("js"), {QStringLiteral("JS"), QColor(QStringLiteral("#c9b31b"))}},
        {QStringLiteral("mjs"), {QStringLiteral("JS"), QColor(QStringLiteral("#c9b31b"))}},
        {QStringLiteral("cjs"), {QStringLiteral("JS"), QColor(QStringLiteral("#c9b31b"))}},
        {QStringLiteral("jsx"), {QStringLiteral("JX"), QColor(QStringLiteral("#61dafb"))}},
        {QStringLiteral("ts"), {QStringLiteral("TS"), QColor(QStringLiteral("#3178c6"))}},
        {QStringLiteral("tsx"), {QStringLiteral("TX"), QColor(QStringLiteral("#3178c6"))}},
        {QStringLiteral("c"), {QStringLiteral("C"), QColor(QStringLiteral("#599eff"))}},
        {QStringLiteral("cc"), {QStringLiteral("C+"), QColor(QStringLiteral("#00599c"))}},
        {QStringLiteral("cpp"), {QStringLiteral("C+"), QColor(QStringLiteral("#00599c"))}},
        {QStringLiteral("cxx"), {QStringLiteral("C+"), QColor(QStringLiteral("#00599c"))}},
        {QStringLiteral("h"), {QStringLiteral("H"), QColor(QStringLiteral("#599eff"))}},
        {QStringLiteral("hpp"), {QStringLiteral("H+"), QColor(QStringLiteral("#00599c"))}},
        {QStringLiteral("hh"), {QStringLiteral("H+"), QColor(QStringLiteral("#00599c"))}},
        {QStringLiteral("hxx"), {QStringLiteral("H+"), QColor(QStringLiteral("#00599c"))}},
        {QStringLiteral("md"), {QStringLiteral("MD"), QColor(QStringLiteral("#6c707e"))}},
        {QStringLiteral("markdown"), {QStringLiteral("MD"), QColor(QStringLiteral("#6c707e"))}},
        {QStringLiteral("rst"), {QStringLiteral("RS"), QColor(QStringLiteral("#6c707e"))}},
        {QStringLiteral("txt"), {QStringLiteral("T"), QColor(QStringLiteral("#6c707e"))}},
        {QStringLiteral("log"), {QStringLiteral("LOG"), QColor(QStringLiteral("#8c8f95"))}},
        {QStringLiteral("toml"), {QStringLiteral("TM"), QColor(QStringLiteral("#9c4221"))}},
        {QStringLiteral("yaml"), {QStringLiteral("Y"), QColor(QStringLiteral("#cb171e"))}},
        {QStringLiteral("yml"), {QStringLiteral("Y"), QColor(QStringLiteral("#cb171e"))}},
        {QStringLiteral("xml"), {QStringLiteral("<>"), QColor(QStringLiteral("#e37933"))}},
        {QStringLiteral("html"), {QStringLiteral("<>"), QColor(QStringLiteral("#e34c26"))}},
        {QStringLiteral("htm"), {QStringLiteral("<>"), QColor(QStringLiteral("#e34c26"))}},
        {QStringLiteral("css"), {QStringLiteral("#"), QColor(QStringLiteral("#563d7c"))}},
        {QStringLiteral("scss"), {QStringLiteral("#"), QColor(QStringLiteral("#c6538c"))}},
        {QStringLiteral("sh"), {QStringLiteral("$"), QColor(QStringLiteral("#4eaa25"))}},
        {QStringLiteral("bash"), {QStringLiteral("$"), QColor(QStringLiteral("#4eaa25"))}},
        {QStringLiteral("zsh"), {QStringLiteral("$"), QColor(QStringLiteral("#4eaa25"))}},
        {QStringLiteral("fish"), {QStringLiteral("$"), QColor(QStringLiteral("#4eaa25"))}},
        {QStringLiteral("sql"), {QStringLiteral("SQ"), QColor(QStringLiteral("#e38c00"))}},
        {QStringLiteral("java"), {QStringLiteral("J"), QColor(QStringLiteral("#b07219"))}},
        {QStringLiteral("kt"), {QStringLiteral("KT"), QColor(QStringLiteral("#7f52ff"))}},
        {QStringLiteral("kts"), {QStringLiteral("KT"), QColor(QStringLiteral("#7f52ff"))}},
        {QStringLiteral("rs"), {QStringLiteral("RS"), QColor(QStringLiteral("#c46a2a"))}},
        {QStringLiteral("go"), {QStringLiteral("GO"), QColor(QStringLiteral("#00add8"))}},
        {QStringLiteral("rb"), {QStringLiteral("RB"), QColor(QStringLiteral("#cc342d"))}},
        {QStringLiteral("php"), {QStringLiteral("PHP"), QColor(QStringLiteral("#777bb4"))}},
        {QStringLiteral("cs"), {QStringLiteral("C#"), QColor(QStringLiteral("#178600"))}},
        {QStringLiteral("swift"), {QStringLiteral("SW"), QColor(QStringLiteral("#f05138"))}},
        {QStringLiteral("lua"), {QStringLiteral("LUA"), QColor(QStringLiteral("#4b6fbf"))}},
        {QStringLiteral("dart"), {QStringLiteral("DA"), QColor(QStringLiteral("#00b4ab"))}},
        {QStringLiteral("cmake"), {QStringLiteral("CM"), QColor(QStringLiteral("#064f8c"))}},
        {QStringLiteral("gradle"), {QStringLiteral("GR"), QColor(QStringLiteral("#02303a"))}},
        {QStringLiteral("xlsx"), {QStringLiteral("X"), QColor(QStringLiteral("#217346"))}},
        {QStringLiteral("xls"), {QStringLiteral("X"), QColor(QStringLiteral("#217346"))}},
        {QStringLiteral("csv"), {QStringLiteral("CSV"), QColor(QStringLiteral("#217346"))}},
        {QStringLiteral("tsv"), {QStringLiteral("TSV"), QColor(QStringLiteral("#217346"))}},
        {QStringLiteral("pdf"), {QStringLiteral("PDF"), QColor(QStringLiteral("#d93025"))}},
        {QStringLiteral("png"), {QStringLiteral("IMG"), QColor(QStringLiteral("#7b68ee"))}},
        {QStringLiteral("jpg"), {QStringLiteral("IMG"), QColor(QStringLiteral("#7b68ee"))}},
        {QStringLiteral("jpeg"), {QStringLiteral("IMG"), QColor(QStringLiteral("#7b68ee"))}},
        {QStringLiteral("gif"), {QStringLiteral("IMG"), QColor(QStringLiteral("#7b68ee"))}},
        {QStringLiteral("webp"), {QStringLiteral("IMG"), QColor(QStringLiteral("#7b68ee"))}},
        {QStringLiteral("svg"), {QStringLiteral("SVG"), QColor(QStringLiteral("#ffb13b"))}},
        {QStringLiteral("zip"), {QStringLiteral("ZIP"), QColor(QStringLiteral("#b8a037"))}},
        {QStringLiteral("gz"), {QStringLiteral("GZ"), QColor(QStringLiteral("#b8a037"))}},
        {QStringLiteral("tar"), {QStringLiteral("TAR"), QColor(QStringLiteral("#b8a037"))}},
        {QStringLiteral("lock"), {QStringLiteral("LK"), QColor(QStringLiteral("#8c8f95"))}},
        {QStringLiteral("env"), {QStringLiteral("ENV"), QColor(QStringLiteral("#8c8f95"))}},
    };

    if (byExtension.contains(extension)) {
        return byExtension.value(extension);
    }

    const QString label = extension.isEmpty() ? fileName.left(2).toUpper() : extension.left(2).toUpper();
    return {label.isEmpty() ? QStringLiteral("?") : label, QColor(QStringLiteral("#6c707e"))};
}

QString fileTypeIconName(const QString& path)
{
    const QFileInfo info(path);
    const QString fileName = info.fileName().toLower();
    const QString extension = info.suffix().toLower();

    static const QHash<QString, QString> byName{
        {QStringLiteral("cmakelists.txt"), QStringLiteral("config")},
        {QStringLiteral("dockerfile"), QStringLiteral("docker")},
        {QStringLiteral("makefile"), QStringLiteral("makefile")},
        {QStringLiteral(".gitignore"), QStringLiteral("gitignore")},
        {QStringLiteral(".gitattributes"), QStringLiteral("gitignore")},
        {QStringLiteral("pyproject.toml"), QStringLiteral("pyprojectToml")},
        {QStringLiteral("requirements.txt"), QStringLiteral("requirements")},
        {QStringLiteral("pipfile"), QStringLiteral("pipenv")},
        {QStringLiteral("license"), QStringLiteral("license")},
    };
    const auto byNameIt = byName.constFind(fileName);
    if (byNameIt != byName.constEnd()) {
        return QStringLiteral("fileTypes/") + byNameIt.value();
    }

    static const QHash<QString, QString> byExtension{
        {QStringLiteral("py"), QStringLiteral("python")},
        {QStringLiteral("pyi"), QStringLiteral("python")},
        {QStringLiteral("pyw"), QStringLiteral("python")},
        {QStringLiteral("json"), QStringLiteral("json")},
        {QStringLiteral("jsonc"), QStringLiteral("json")},
        {QStringLiteral("js"), QStringLiteral("javaScript")},
        {QStringLiteral("mjs"), QStringLiteral("javaScript")},
        {QStringLiteral("cjs"), QStringLiteral("javaScript")},
        {QStringLiteral("jsx"), QStringLiteral("jsx")},
        {QStringLiteral("ts"), QStringLiteral("typeScript")},
        {QStringLiteral("tsx"), QStringLiteral("tsx")},
        {QStringLiteral("c"), QStringLiteral("c")},
        {QStringLiteral("h"), QStringLiteral("h")},
        {QStringLiteral("cc"), QStringLiteral("cpp")},
        {QStringLiteral("cpp"), QStringLiteral("cpp")},
        {QStringLiteral("cxx"), QStringLiteral("cpp")},
        {QStringLiteral("hpp"), QStringLiteral("cpp")},
        {QStringLiteral("hh"), QStringLiteral("cpp")},
        {QStringLiteral("hxx"), QStringLiteral("cpp")},
        {QStringLiteral("md"), QStringLiteral("markdown")},
        {QStringLiteral("markdown"), QStringLiteral("markdown")},
        {QStringLiteral("rst"), QStringLiteral("rst")},
        {QStringLiteral("txt"), QStringLiteral("text")},
        {QStringLiteral("log"), QStringLiteral("log")},
        {QStringLiteral("toml"), QStringLiteral("toml")},
        {QStringLiteral("yaml"), QStringLiteral("yaml")},
        {QStringLiteral("yml"), QStringLiteral("yaml")},
        {QStringLiteral("xml"), QStringLiteral("xml")},
        {QStringLiteral("html"), QStringLiteral("html")},
        {QStringLiteral("htm"), QStringLiteral("html")},
        {QStringLiteral("css"), QStringLiteral("css")},
        {QStringLiteral("scss"), QStringLiteral("scss")},
        {QStringLiteral("sh"), QStringLiteral("shell")},
        {QStringLiteral("bash"), QStringLiteral("shell")},
        {QStringLiteral("zsh"), QStringLiteral("shell")},
        {QStringLiteral("fish"), QStringLiteral("shell")},
        {QStringLiteral("sql"), QStringLiteral("sql")},
        {QStringLiteral("java"), QStringLiteral("java")},
        {QStringLiteral("kt"), QStringLiteral("kotlin")},
        {QStringLiteral("kts"), QStringLiteral("kotlin")},
        {QStringLiteral("rs"), QStringLiteral("rust")},
        {QStringLiteral("go"), QStringLiteral("go")},
        {QStringLiteral("rb"), QStringLiteral("ruby")},
        {QStringLiteral("php"), QStringLiteral("php")},
        {QStringLiteral("lua"), QStringLiteral("lua")},
        {QStringLiteral("dart"), QStringLiteral("dart")},
        {QStringLiteral("cmake"), QStringLiteral("cmake")},
        {QStringLiteral("lock"), QStringLiteral("lock")},
        {QStringLiteral("env"), QStringLiteral("dotenv")},
        {QStringLiteral("pdf"), QStringLiteral("pdf")},
        {QStringLiteral("xls"), QStringLiteral("xlsx")},
        {QStringLiteral("xlsx"), QStringLiteral("xlsx")},
        {QStringLiteral("cs"), QStringLiteral("Csharp")},
        {QStringLiteral("swift"), QStringLiteral("swiftLang")},
        {QStringLiteral("gradle"), QStringLiteral("gradle")},
        {QStringLiteral("csv"), QStringLiteral("csv")},
        {QStringLiteral("tsv"), QStringLiteral("csv")},
        {QStringLiteral("png"), QStringLiteral("image")},
        {QStringLiteral("jpg"), QStringLiteral("image")},
        {QStringLiteral("jpeg"), QStringLiteral("image")},
        {QStringLiteral("gif"), QStringLiteral("image")},
        {QStringLiteral("webp"), QStringLiteral("image")},
        {QStringLiteral("svg"), QStringLiteral("image")},
        {QStringLiteral("zip"), QStringLiteral("archive")},
        {QStringLiteral("gz"), QStringLiteral("archive")},
        {QStringLiteral("tar"), QStringLiteral("archive")},
        {QStringLiteral("vue"), QStringLiteral("vue")},
    };
    const auto byExtensionIt = byExtension.constFind(extension);
    if (byExtensionIt == byExtension.constEnd()) {
        return {};
    }
    return QStringLiteral("fileTypes/") + byExtensionIt.value();
}

QIcon makeDocumentIcon(const QString& label, const QColor& accent, const QColor& outline)
{
    QIcon icon;
    for (int scale : {1, 2}) {
        QPixmap pixmap(16 * scale, 16 * scale);
        pixmap.setDevicePixelRatio(scale);
        pixmap.fill(Qt::transparent);

        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.scale(scale, scale);

        QPainterPath page;
        page.moveTo(3.0, 1.0);
        page.lineTo(10.0, 1.0);
        page.lineTo(13.5, 4.5);
        page.lineTo(13.5, 15.0);
        page.lineTo(3.0, 15.0);
        page.closeSubpath();

        painter.setPen(QPen(outline, 0.8));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(page);

        QPainterPath fold;
        fold.moveTo(10.0, 1.0);
        fold.lineTo(10.0, 4.5);
        fold.lineTo(13.5, 4.5);
        painter.drawPath(fold);

        painter.setPen(Qt::NoPen);
        painter.setBrush(accent);
        painter.drawRoundedRect(QRectF(3.6, 9.2, 9.2, 4.8), 1.0, 1.0);

        const QColor textColor = accent.lightness() > 165 ? QColor(QStringLiteral("#1f2329")) : QColor(Qt::white);
        QFont font = painter.font();
        font.setBold(true);
        font.setPixelSize(label.size() >= 3 ? 4.4 : 5.6);
        painter.setFont(font);
        painter.setPen(textColor);
        painter.drawText(QRectF(3.6, 9.2, 9.2, 4.8), Qt::AlignCenter, label);

        painter.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

const QHash<QString, QStyle::StandardPixmap>& standardIcons()
{
    static const QHash<QString, QStyle::StandardPixmap> icons{
        {QStringLiteral("new"), QStyle::SP_FileIcon},
        {QStringLiteral("file"), QStyle::SP_FileIcon},
        {QStringLiteral("folder"), QStyle::SP_DirIcon},
        {QStringLiteral("open"), QStyle::SP_DialogOpenButton},
        {QStringLiteral("openFolder"), QStyle::SP_DirOpenIcon},
        {QStringLiteral("save"), QStyle::SP_DialogSaveButton},
        {QStringLiteral("undo"), QStyle::SP_ArrowBack},
        {QStringLiteral("redo"), QStyle::SP_ArrowForward},
        {QStringLiteral("find"), QStyle::SP_FileDialogContentsView},
        {QStringLiteral("search"), QStyle::SP_FileDialogContentsView},
        {QStringLiteral("replace"), QStyle::SP_FileDialogDetailedView},
        {QStringLiteral("run"), QStyle::SP_MediaPlay},
        {QStringLiteral("stop"), QStyle::SP_MediaStop},
        {QStringLiteral("debug"), QStyle::SP_ComputerIcon},
        {QStringLiteral("terminal"), QStyle::SP_ComputerIcon},
        {QStringLiteral("git"), QStyle::SP_DirLinkIcon},
        {QStringLiteral("structure"), QStyle::SP_FileDialogListView},
        {QStringLiteral("ai"), QStyle::SP_MessageBoxInformation},
        {QStringLiteral("mcp"), QStyle::SP_ComputerIcon},
        {QStringLiteral("settings"), QStyle::SP_FileDialogDetailedView},
        {QStringLiteral("close"), QStyle::SP_TitleBarCloseButton},
        {QStringLiteral("minimize"), QStyle::SP_TitleBarMinButton},
        {QStringLiteral("maximize"), QStyle::SP_TitleBarMaxButton},
        {QStringLiteral("restore"), QStyle::SP_TitleBarNormalButton},
        {QStringLiteral("split-right"), QStyle::SP_TitleBarNormalButton},
        {QStringLiteral("split-down"), QStyle::SP_TitleBarNormalButton},
        {QStringLiteral("more"), QStyle::SP_ToolBarHorizontalExtensionButton},
        {QStringLiteral("refresh"), QStyle::SP_BrowserReload},
        {QStringLiteral("back"), QStyle::SP_ArrowBack},
        {QStringLiteral("forward"), QStyle::SP_ArrowForward},
        {QStringLiteral("up"), QStyle::SP_ArrowUp},
        {QStringLiteral("down"), QStyle::SP_ArrowDown},
        {QStringLiteral("warning"), QStyle::SP_MessageBoxWarning},
        {QStringLiteral("error"), QStyle::SP_MessageBoxCritical},
        {QStringLiteral("info"), QStyle::SP_MessageBoxInformation},
        {QStringLiteral("question"), QStyle::SP_MessageBoxQuestion},
    };
    return icons;
}

QIcon resourceIcon(const QString& name)
{
    // The bundled icon set ships a light and a dark variant; prefer the one
    // matching the active theme and fall back to the light artwork.
    const bool dark = Theme::currentVariant() != Theme::Variant::Light;
    const QStringList bases = dark ? QStringList{name + QStringLiteral("_dark"), name} : QStringList{name};
    for (const QString& base : bases) {
        for (const QString& suffix : {QStringLiteral(".svg"), QStringLiteral(".png")}) {
            const QString path = QStringLiteral(":/icons/") + base + suffix;
            if (QFile::exists(path)) {
                return QIcon(path);
            }
        }
    }
    return {};
}

} // namespace

IconRegistry& IconRegistry::instance()
{
    static IconRegistry registry;
    return registry;
}

void IconRegistry::setPluginIconResolver(std::function<QIcon(const QString&)> resolver)
{
    m_pluginResolver = std::move(resolver);
}

QIcon IconRegistry::icon(const QString& name) const
{
    const auto it = standardIcons().find(name);
    return icon(name, it == standardIcons().end() ? QStyle::SP_FileIcon : it.value());
}

QIcon IconRegistry::icon(const QString& name, QStyle::StandardPixmap fallback) const
{
    if (m_pluginResolver) {
        const QIcon pluginIcon = m_pluginResolver(name);
        if (!pluginIcon.isNull()) {
            return pluginIcon;
        }
    }

    const QIcon bundled = resourceIcon(name);
    if (!bundled.isNull()) {
        return bundled;
    }

    if (QApplication* app = qobject_cast<QApplication*>(QApplication::instance())) {
        return app->style()->standardIcon(fallback);
    }
    return QIcon::fromTheme(name);
}

QIcon IconRegistry::fileIcon(const QString& path) const
{
    const QString themeName = Theme::name(Theme::currentVariant());

    // Prefer the bundled expui file-type icon when one exists for this type.
    const QString bundledName = fileTypeIconName(path);
    if (!bundledName.isEmpty()) {
        const QString key = QStringLiteral("bundled:") + bundledName + themeName;
        const auto cached = m_fileIconCache.constFind(key);
        if (cached != m_fileIconCache.constEnd()) {
            return cached.value();
        }
        const QIcon bundled = resourceIcon(bundledName);
        if (!bundled.isNull()) {
            m_fileIconCache.insert(key, bundled);
            return bundled;
        }
    }

    const FileTypeStyle style = fileTypeStyle(path);
    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    const QString key =
        style.label + style.color.name() + tokens.textMuted.name() + Theme::name(Theme::currentVariant());

    const auto it = m_fileIconCache.constFind(key);
    if (it != m_fileIconCache.constEnd()) {
        return it.value();
    }

    const QIcon icon = makeDocumentIcon(style.label, style.color, tokens.textMuted);
    m_fileIconCache.insert(key, icon);
    return icon;
}

QStringList IconRegistry::names() const
{
    QStringList result = standardIcons().keys();
    result.sort();
    return result;
}

} // namespace loom
