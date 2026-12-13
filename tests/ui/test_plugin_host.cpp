// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "plugin/PluginManager.h"
#include "plugin/WasmPluginHost.h"
#include "settings/Settings.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace loom;

class TestPluginHost : public QObject
{
    Q_OBJECT

private slots:
    void executeCommand();
    void wasmHost();
};

void TestPluginHost::executeCommand()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString pluginDir = dir.filePath(QStringLiteral("plugins/commands"));
    QVERIFY(QDir().mkpath(pluginDir));

    QFile manifest(pluginDir + QStringLiteral("/plugin.toml"));
    QVERIFY(manifest.open(QIODevice::WriteOnly));
    manifest.write("id = \"sample.commands\"\n"
                   "name = \"Sample Commands\"\n"
                   "version = \"1.0.0\"\n"
                   "type = \"code\"\n"
                   "\n"
                   "[runtime]\n"
                   "program = \"" TEST_PYTHON_EXECUTABLE "\"\n"
                   "args = [\"plugin.py\"]\n"
                   "\n"
                   "[[commands]]\n"
                   "id = \"sample.hello\"\n"
                   "title = \"Sample: Hello\"\n"
                   "\n"
                   "[[tool_windows]]\n"
                   "id = \"output\"\n"
                   "title = \"Plugin Output\"\n"
                   "command = \"sample.hello\"\n");
    manifest.close();

    QFile script(pluginDir + QStringLiteral("/plugin.py"));
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write("import sys, json\n"
                 "for line in sys.stdin:\n"
                 "    msg = json.loads(line)\n"
                 "    method = msg.get('method')\n"
                 "    rid = msg.get('id')\n"
                 "    if method == 'initialize':\n"
                 "        print(json.dumps({'jsonrpc':'2.0','id':rid,'result':{'apiVersion':1}}), flush=True)\n"
                 "    elif method == 'activate':\n"
                 "        pass\n"
                 "    elif method == 'executeCommand':\n"
                 "        print(json.dumps({'jsonrpc':'2.0','id':rid,'result':{'message':'ran ' + "
                 "msg['params']['command']}}), flush=True)\n"
                 "    elif rid is not None:\n"
                 "        print(json.dumps({'jsonrpc':'2.0','id':rid,'result':{}}), flush=True)\n");
    script.close();

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(dir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    PluginManager manager;
    manager.setSearchPaths({dir.filePath(QStringLiteral("plugins"))});
    QCOMPARE(manager.plugins().size(), 1);
    QVERIFY(manager.plugins().first().capabilities.contains(QStringLiteral("runtime")));
    QCOMPARE(manager.plugins().first().toolWindows.size(), 1);
    manager.setEnabled(QStringLiteral("sample.commands"), true);

    QString result;
    bool done = false;
    manager.executeCommand(QStringLiteral("sample.hello"), [&](bool ok, const QString& text) {
        result = ok ? text : QStringLiteral("error: ") + text;
        done = true;
    });

    QTRY_VERIFY_WITH_TIMEOUT(done, 10000);
    QCOMPARE(result, QStringLiteral("ran sample.hello"));

    service.setConfigPathForTests({});
}

void TestPluginHost::wasmHost()
{
    if (!WasmPluginHost::available()) {
        QSKIP("wasmer is not installed");
    }

    QString error;
    const QByteArray response = WasmPluginHost::execute(QStringLiteral(TEST_FIXTURE_DIR "/wasm/echo.wasm"),
                                                        QByteArrayLiteral("{\"hello\":1}"), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(response, QByteArrayLiteral("{\"hello\":1}"));
}

QTEST_GUILESS_MAIN(TestPluginHost)

#include "test_plugin_host.moc"
