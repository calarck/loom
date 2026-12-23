// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/MainWindow.h"
#include "workbench/Theme.h"

#include "app/CrashHandler.h"
#include "editor/SyntaxLanguage.h"
#include "editor/TreeSitterHighlighter.h"
#include "mcp/McpServer.h"
#include "mcp/McpStdioBridge.h"
#include "settings/Settings.h"
#include "vcs/GitCredentials.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmap>
#include <QStyle>
#include <QStyleFactory>
#include <QTimer>
#include <QTranslator>

#include <cstdio>
#include <cstring>

int main(int argc, char* argv[])
{
    if (qEnvironmentVariableIsSet("LOOM_GIT_CREDENTIAL_HELPER")) {
        return loom::runGitCredentialHelper(argc, argv);
    }

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--mcp-stdio") == 0) {
            QCoreApplication app(argc, argv);
            QCoreApplication::setApplicationName(QStringLiteral("Loom"));
            QCoreApplication::setApplicationVersion(QStringLiteral("0.1.1"));

            QString project = QDir::currentPath();
            const QStringList arguments = app.arguments();
            for (int j = 0; j + 1 < arguments.size(); ++j) {
                if (arguments.at(j) == QStringLiteral("--project")) {
                    project = arguments.at(j + 1);
                }
            }

            loom::McpStdioBridge bridge;
            QString bridgeError;
            if (bridge.connectToRunningInstance(&bridgeError)) {
                QObject::connect(&bridge, &loom::McpStdioBridge::finished, &app, &QCoreApplication::quit);
                bridge.start();
                return app.exec();
            }

            loom::McpServer server;
            server.setWorkspaceRoot(project);
            server.serveStdio();
            return app.exec();
        }
    }

#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    // Let file dialogs go through the desktop portal so they use the system file chooser.
    // The app's look is driven by the Fusion style and Loom's own stylesheet, so the
    // platform theme only affects native dialogs and desktop integration. An explicit
    // QT_QPA_PLATFORMTHEME from the user still wins.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORMTHEME")) {
        qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");
    }
#endif

    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Loom"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.1"));
    QCoreApplication::setOrganizationName(QStringLiteral("Loom IDE contributors"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/loom.svg")));

    if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion"))) {
        QApplication::setStyle(fusion);
    }

    loom::SettingsService::instance().load();
    loom::installCrashHandler();

    loom::Theme::apply(app, loom::Theme::fromName(loom::SettingsService::instance().settings().theme));

    QTranslator translator;
    if (loom::SettingsService::instance().settings().language == QStringLiteral("zh_CN") &&
        translator.load(QStringLiteral(":/i18n/loom_zh_CN.qm"))) {
        app.installTranslator(&translator);
    }

    if (app.arguments().contains(QStringLiteral("--translation-smoke"))) {
        QTranslator probe;
        if (!probe.load(QStringLiteral(":/i18n/loom_zh_CN.qm"))) {
            return 1;
        }
        QCoreApplication::installTranslator(&probe);
        return QCoreApplication::translate("loom::MainWindow", "File") == QStringLiteral("文件") ? 0 : 1;
    }

    if (app.arguments().contains(QStringLiteral("--syntax-smoke"))) {
        bool ok = true;
        const QHash<QString, QString> samples{
            {QStringLiteral("cpp"),
             QStringLiteral("#include <vector>\nclass Foo {\npublic:\n    int value = 42;\n};\n")},
            {QStringLiteral("python"),
             QStringLiteral("def greet(name: str) -> str:\n    # comment\n    return f\"hello {name}\"\n")},
            {QStringLiteral("javascript"),
             QStringLiteral("export function add(a, b) {\n  // comment\n  return a + b;\n}\n")},
        };
        for (auto it = samples.cbegin(); it != samples.cend(); ++it) {
            loom::SyntaxLanguage* language = loom::SyntaxRegistry::instance().languageById(it.key());
            const auto spans = language ? loom::TreeSitterHighlighter::computeSpans(language, it.value())
                                        : QVector<QVector<loom::SyntaxSpan>>{};
            int count = 0;
            for (const auto& line : spans) {
                count += line.size();
            }
            if (!language || count == 0) {
                qWarning() << "Syntax smoke failed for" << it.key() << "spans:" << count;
                ok = false;
            }
        }
        return ok ? 0 : 1;
    }

    const QStringList arguments = app.arguments();

    if (arguments.contains(QStringLiteral("--dump-theme-tokens"))) {
        QJsonArray variants;
        for (auto variant :
             {loom::Theme::Variant::Dark, loom::Theme::Variant::Light, loom::Theme::Variant::HighContrast}) {
            variants.append(loom::Theme::snapshot(variant));
        }
        const QByteArray json =
            QJsonDocument(QJsonObject{{QStringLiteral("variants"), variants}}).toJson(QJsonDocument::Indented);
        std::fwrite(json.constData(), 1, size_t(json.size()), stdout);
        return 0;
    }

    if (arguments.contains(QStringLiteral("--screenshot-dir"))) {
        const QString directory = arguments.value(arguments.indexOf(QStringLiteral("--screenshot-dir")) + 1);
        if (directory.isEmpty() || !QDir().mkpath(directory)) {
            return 1;
        }

        const QList<QSize> sizes{QSize(1440, 900), QSize(1920, 1080), QSize(900, 600)};
        for (auto variant :
             {loom::Theme::Variant::Dark, loom::Theme::Variant::Light, loom::Theme::Variant::HighContrast}) {
            for (const QSize& size : sizes) {
                loom::MainWindow window(false, false);
                window.applyTheme(variant);
                window.resize(size);
                window.show();
                app.processEvents();

                const QPixmap pixmap = window.grab();
                pixmap.save(QStringLiteral("%1/loom-%2-%3x%4.png")
                                .arg(directory, loom::Theme::name(variant))
                                .arg(size.width())
                                .arg(size.height()));
                window.close();
            }
        }
        return 0;
    }

    loom::MainWindow window(!arguments.contains(QStringLiteral("--smoke-test")));
    if (arguments.contains(QStringLiteral("--smoke-test"))) {
        window.show();
    } else {
        window.showMaximized();
    }

    for (int i = 1; i < arguments.size(); ++i) {
        if (!arguments.at(i).startsWith(QLatin1Char('-'))) {
            if (QFileInfo(arguments.at(i)).isDir()) {
                window.openFolderPath(arguments.at(i));
            } else {
                window.openPath(arguments.at(i));
            }
            break;
        }
    }

    if (app.arguments().contains(QStringLiteral("--smoke-test"))) {
        QTimer::singleShot(250, &app, &QCoreApplication::quit);
    }

    return app.exec();
}
