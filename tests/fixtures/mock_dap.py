#!/usr/bin/env python3
"""Minimal DAP adapter used by Loom's integration tests."""

import json
import sys

_sequence = 0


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


def event(name, body=None):
    global _sequence
    _sequence += 1
    send({"seq": _sequence, "type": "event", "event": name, "body": body or {}})


def response(request, body=None):
    global _sequence
    _sequence += 1
    send(
        {
            "seq": _sequence,
            "type": "response",
            "request_seq": request["seq"],
            "success": True,
            "command": request["command"],
            "body": body or {},
        }
    )


def main():
    source_path = sys.argv[1] if len(sys.argv) > 1 else "sample.py"

    while True:
        message = read_message()
        if message is None:
            break
        if message.get("type") != "request":
            continue

        command = message["command"]
        if command == "initialize":
            response(message, {"supportsConfigurationDoneRequest": True})
            event("initialized")
        elif command == "setBreakpoints":
            response(message, {"breakpoints": [{"verified": True, "line": 2}]})
        elif command == "launch":
            response(message, {})
        elif command == "configurationDone":
            response(message, {})
            event("stopped", {"threadId": 1, "reason": "breakpoint", "allThreadsStopped": True})
        elif command == "stackTrace":
            response(
                message,
                {
                    "stackFrames": [
                        {
                            "id": 1,
                            "name": "main",
                            "source": {"path": source_path},
                            "line": 2,
                            "column": 1,
                        }
                    ]
                },
            )
        elif command == "scopes":
            response(message, {"scopes": [{"name": "Locals", "variablesReference": 10, "expensive": False}]})
        elif command == "variables":
            response(message, {"variables": [{"name": "x", "value": "42", "type": "int", "variablesReference": 0}]})
        elif command == "continue":
            response(message, {"allThreadsContinued": True})
            event("terminated")
            break
        elif command == "disconnect":
            response(message, {})
            break
        else:
            response(message, {})


if __name__ == "__main__":
    main()
