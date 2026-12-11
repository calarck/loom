#!/usr/bin/env python3
"""Minimal LSP server used by Loom's integration tests."""

import json
import sys


def read_message():
    headers = {}
    while True:
        line = sys.stdin.buffer.readline()
        if not line:
            return None
        line = line.strip()
        if not line:
            break
        key, _, value = line.decode("utf-8").partition(":")
        headers[key.lower()] = value.strip()
    length = int(headers.get("content-length", "0"))
    if length == 0:
        return None
    return json.loads(sys.stdin.buffer.read(length))


def send(message):
    payload = json.dumps(message).encode("utf-8")
    sys.stdout.buffer.write(b"Content-Length: " + str(len(payload)).encode() + b"\r\n\r\n" + payload)
    sys.stdout.buffer.flush()


def main():
    last_uri = ""
    completion_count = 0
    configuration_request_id = 900
    tsserver_configuration_request_id = 901
    while True:
        message = read_message()
        if message is None:
            break

        method = message.get("method")
        request_id = message.get("id")

        if method is None and request_id == configuration_request_id:
            result = message.get("result") or [{}]
            python_path = result[0].get("pythonPath", "")
            send(
                {
                    "jsonrpc": "2.0",
                    "method": "window/logMessage",
                    "params": {"type": 3, "message": "pythonPath=" + python_path},
                }
            )
        elif method is None and request_id == tsserver_configuration_request_id:
            result = message.get("result") or [{}]
            tsserver = (result[0].get("typescript") or {}).get("tsserver") or {}
            send(
                {
                    "jsonrpc": "2.0",
                    "method": "window/logMessage",
                    "params": {
                        "type": 3,
                        "message": "tsMemory=" + str(tsserver.get("maxTsServerMemory", "")),
                    },
                }
            )
        elif method == "initialize":
            send(
                {
                    "jsonrpc": "2.0",
                    "id": request_id,
                    "result": {
                        "capabilities": {
                            "textDocumentSync": 1,
                            "completionProvider": {},
                            "definitionProvider": True,
                        }
                    },
                }
            )
        elif method == "initialized":
            send(
                {
                    "jsonrpc": "2.0",
                    "id": configuration_request_id,
                    "method": "workspace/configuration",
                    "params": {"items": [{"section": "python"}]},
                }
            )
            send(
                {
                    "jsonrpc": "2.0",
                    "id": tsserver_configuration_request_id,
                    "method": "workspace/configuration",
                    "params": {"items": [{"section": ""}]},
                }
            )
        elif method == "shutdown":
            send({"jsonrpc": "2.0", "id": request_id, "result": None})
        elif method == "$/cancelRequest":
            send(
                {
                    "jsonrpc": "2.0",
                    "method": "window/logMessage",
                    "params": {"type": 3, "message": "cancelled"},
                }
            )
        elif method == "exit":
            break
        elif method == "textDocument/didOpen":
            document = message["params"]["textDocument"]
            uri = document["uri"]
            last_uri = uri
            send(
                {
                    "jsonrpc": "2.0",
                    "method": "window/logMessage",
                    "params": {"type": 3, "message": "opened " + document.get("languageId", "")},
                }
            )
            send(
                {
                    "jsonrpc": "2.0",
                    "method": "textDocument/publishDiagnostics",
                    "params": {
                        "uri": uri,
                        "diagnostics": [
                            {
                                "range": {
                                    "start": {"line": 0, "character": 0},
                                    "end": {"line": 0, "character": 3},
                                },
                                "severity": 1,
                                "source": "mock",
                                "message": "mock error",
                            }
                        ],
                    },
                }
            )
        elif method == "textDocument/completion":
            completion_count += 1
            if completion_count == 1:
                continue
            send(
                {
                    "jsonrpc": "2.0",
                    "id": request_id,
                    "result": [
                        {
                            "label": "mockItem",
                            "detail": "mock detail",
                            "insertText": "mockItem",
                        }
                    ],
                }
            )
        elif method == "textDocument/hover":
            send(
                {
                    "jsonrpc": "2.0",
                    "id": request_id,
                    "result": {
                        "contents": {"kind": "markdown", "value": "**mock hover**"},
                        "range": {
                            "start": {"line": 0, "character": 0},
                            "end": {"line": 0, "character": 3},
                        },
                    },
                }
            )
        elif method == "textDocument/documentSymbol":
            send(
                {
                    "jsonrpc": "2.0",
                    "id": request_id,
                    "result": [
                        {
                            "name": "mockFunction",
                            "kind": 12,
                            "range": {
                                "start": {"line": 0, "character": 0},
                                "end": {"line": 2, "character": 0},
                            },
                            "selectionRange": {
                                "start": {"line": 0, "character": 4},
                                "end": {"line": 0, "character": 10},
                            },
                        }
                    ],
                }
            )
        elif method == "workspace/symbol":
            send(
                {
                    "jsonrpc": "2.0",
                    "id": request_id,
                    "result": [
                        {
                            "name": "mockSymbol",
                            "kind": 12,
                            "location": {
                                "uri": last_uri,
                                "range": {
                                    "start": {"line": 1, "character": 2},
                                    "end": {"line": 1, "character": 5},
                                },
                            },
                        }
                    ],
                }
            )
        elif method == "textDocument/definition":
            uri = message["params"]["textDocument"]["uri"]
            send(
                {
                    "jsonrpc": "2.0",
                    "id": request_id,
                    "result": [
                        {
                            "uri": uri,
                            "range": {
                                "start": {"line": 2, "character": 4},
                                "end": {"line": 2, "character": 8},
                            },
                        }
                    ],
                }
            )
        elif request_id is not None:
            send({"jsonrpc": "2.0", "id": request_id, "result": None})


if __name__ == "__main__":
    main()
