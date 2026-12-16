#!/usr/bin/env python3
"""Minimal ACP agent used by Loom's integration tests."""

import json
import sys


def send(message):
    sys.stdout.write(json.dumps(message) + "\n")
    sys.stdout.flush()


def update(session_update, **fields):
    send(
        {
            "jsonrpc": "2.0",
            "method": "session/update",
            "params": {"sessionId": "mock-session", "update": {"sessionUpdate": session_update, **fields}},
        }
    )


def main():
    read_path = sys.argv[1] if len(sys.argv) > 1 else None
    pending_prompt = None
    session_counter = 0

    config_options = [
        {
            "id": "model",
            "name": "Model",
            "category": "model",
            "type": "select",
            "currentValue": "mock-model",
            "options": [
                {"value": "mock-model", "name": "Mock Model"},
                {"value": "mock-model-2", "name": "Mock Model 2"},
            ],
        },
        {
            "id": "effort",
            "name": "Reasoning",
            "category": "thought_level",
            "type": "select",
            "currentValue": "medium",
            "options": [
                {"value": "low", "name": "Low"},
                {"value": "medium", "name": "Medium"},
                {"value": "high", "name": "High"},
            ],
        },
        {
            "id": "mode",
            "name": "Mode",
            "category": "mode",
            "type": "select",
            "currentValue": "mock-mode",
            "options": [
                {"value": "mock-mode", "name": "Mock Mode"},
                {"value": "mock-mode-2", "name": "Mock Mode 2"},
            ],
        },
    ]

    for raw in sys.stdin:
        raw = raw.strip()
        if not raw:
            continue

        message = json.loads(raw)
        method = message.get("method")
        request_id = message.get("id")

        if method == "initialize":
            send(
                {
                    "jsonrpc": "2.0",
                    "id": request_id,
                    "result": {"protocolVersion": 1, "agentCapabilities": {"loadSession": True, "sessionCapabilities": {"list": {}}}},
                }
            )
        elif method == "session/list":
            cwd = message["params"].get("cwd", "")
            send(
                {
                    "jsonrpc": "2.0",
                    "id": request_id,
                    "result": {
                        "sessions": [
                            {
                                "sessionId": "mock-session-2",
                                "cwd": cwd,
                                "title": "Session from another editor",
                                "updatedAt": "2026-12-14T08:00:00Z",
                            }
                        ]
                    },
                }
            )
        elif method == "session/new":
            session_counter += 1
            send(
                {
                    "jsonrpc": "2.0",
                    "id": request_id,
                    "result": {
                        "sessionId": f"mock-session-{session_counter}",
                        "configOptions": config_options,
                    },
                }
            )
        elif method == "session/set_config_option":
            params = message["params"]
            for option in config_options:
                if option["id"] == params["configId"]:
                    option["currentValue"] = params["value"]
            send({"jsonrpc": "2.0", "id": request_id, "result": {"configOptions": config_options}})
        elif method in ("session/set_model", "session/set_mode"):
            send({"jsonrpc": "2.0", "id": request_id, "result": {}})
        elif method == "session/load":
            session_id = message["params"]["sessionId"]
            send(
                {
                    "jsonrpc": "2.0",
                    "id": request_id,
                    "result": {
                        "sessionId": session_id,
                        "models": {
                            "availableModels": [{"modelId": "mock-model", "name": "Mock Model"}],
                            "currentModelId": "mock-model",
                        },
                        "modes": {
                            "availableModes": [{"modeId": "mock-mode", "name": "Mock Mode"}],
                            "currentModeId": "mock-mode",
                        },
                    },
                }
            )
        elif method == "session/prompt":
            pending_prompt = request_id
            prompt_blocks = message["params"].get("prompt", [])
            image_count = sum(1 for block in prompt_blocks if block.get("type") == "image")
            if image_count:
                update("agent_message_chunk", content={"type": "text", "text": f"images:{image_count}"})
            update("agent_message_chunk", content={"type": "text", "text": "hello from mock"})
            update("subagent_started", subagentId="sub-1", name="helper")
            update(
                "subagent_message_chunk",
                subagentId="sub-1",
                content={"type": "text", "text": "sub hello"},
            )
            update("subagent_finished", subagentId="sub-1")
            update("tool_call", toolCallId="call-1", title="Edit sample", kind="edit", status="pending")
            send(
                {
                    "jsonrpc": "2.0",
                    "id": 100,
                    "method": "session/request_permission",
                    "params": {
                        "sessionId": "mock-session",
                        "toolCall": {"toolCallId": "call-1", "title": "Edit sample", "kind": "edit"},
                        "options": [
                            {"optionId": "allow_once", "name": "Allow once", "kind": "allow_once"},
                            {"optionId": "reject_once", "name": "Reject", "kind": "reject_once"},
                        ],
                    },
                }
            )
        elif method == "exit":
            break
        elif method == "session/cancel":
            continue
        elif request_id == 100:
            if read_path:
                send(
                    {
                        "jsonrpc": "2.0",
                        "id": 101,
                        "method": "fs/read_text_file",
                        "params": {"sessionId": "mock-session", "path": read_path},
                    }
                )
            else:
                update("tool_call_update", toolCallId="call-1", status="completed")
                send({"jsonrpc": "2.0", "id": pending_prompt, "result": {"stopReason": "end_turn"}})
                pending_prompt = None
        elif request_id == 101:
            content = message.get("result", {}).get("content", "")
            update("agent_message_chunk", content={"type": "text", "text": "read:" + content})
            update("tool_call_update", toolCallId="call-1", status="completed")
            send({"jsonrpc": "2.0", "id": pending_prompt, "result": {"stopReason": "end_turn"}})
            pending_prompt = None


if __name__ == "__main__":
    main()
