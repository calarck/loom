#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors
//
// A small DAP adapter for Node.js. It translates Debug Adapter Protocol
// requests from Loom into Chrome DevTools Protocol calls against the V8
// inspector. Requires Node.js 22+ for the global WebSocket client.

'use strict';

const { spawn } = require('node:child_process');
const { pathToFileURL, fileURLToPath } = require('node:url');
const path = require('node:path');

let sequence = 0;
let inputBuffer = Buffer.alloc(0);

let debuggee = null;
let socket = null;
let cdpSequence = 0;
let cdpReady = false;
let pendingLaunch = null;
let pausedFrames = [];
let initialPauseHandled = false;
let terminatedSent = false;

const cdpPending = new Map();
const scripts = new Map();
const breakpoints = new Map();
const breakpointIds = new Map();
const variableReferences = new Map();
let nextVariableReference = 1;

function send(message) {
    const payload = Buffer.from(JSON.stringify(message), 'utf8');
    process.stdout.write(`Content-Length: ${payload.length}\r\n\r\n`);
    process.stdout.write(payload);
}

function respond(request, body = {}) {
    send({
        seq: ++sequence,
        type: 'response',
        request_seq: request.seq,
        success: true,
        command: request.command,
        body,
    });
}

function respondError(request, message) {
    send({
        seq: ++sequence,
        type: 'response',
        request_seq: request.seq,
        success: false,
        command: request.command,
        message,
    });
}

function emitEvent(event, body = {}) {
    send({ seq: ++sequence, type: 'event', event, body });
}

function output(text, category = 'console') {
    emitEvent('output', { category, output: text });
}

function sendTerminated() {
    if (terminatedSent) {
        return;
    }
    terminatedSent = true;
    emitEvent('terminated');
}

function drainInput() {
    for (;;) {
        const headerEnd = inputBuffer.indexOf('\r\n\r\n');
        if (headerEnd < 0) {
            return;
        }

        const header = inputBuffer.subarray(0, headerEnd).toString('utf8');
        const match = /content-length:\s*(\d+)/i.exec(header);
        if (!match) {
            inputBuffer = inputBuffer.subarray(headerEnd + 4);
            continue;
        }

        const length = Number(match[1]);
        if (inputBuffer.length < headerEnd + 4 + length) {
            return;
        }

        const payload = inputBuffer.subarray(headerEnd + 4, headerEnd + 4 + length).toString('utf8');
        inputBuffer = inputBuffer.subarray(headerEnd + 4 + length);

        try {
            handleRequest(JSON.parse(payload)).catch((error) => output(`${error}\n`, 'stderr'));
        } catch (error) {
            output(`${error}\n`, 'stderr');
        }
    }
}

process.stdin.on('data', (chunk) => {
    inputBuffer = Buffer.concat([inputBuffer, chunk]);
    drainInput();
});

function cdp(method, params = {}) {
    return new Promise((resolve, reject) => {
        if (!socket || socket.readyState !== WebSocket.OPEN) {
            reject(new Error('CDP is not connected'));
            return;
        }

        const id = ++cdpSequence;
        cdpPending.set(id, { resolve, reject });
        socket.send(JSON.stringify({ id, method, params }));
    });
}

function onCdpMessage(message) {
    if (message.id && cdpPending.has(message.id)) {
        const pending = cdpPending.get(message.id);
        cdpPending.delete(message.id);
        if (message.error) {
            pending.reject(new Error(message.error.message));
        } else {
            pending.resolve(message.result || {});
        }
        return;
    }

    switch (message.method) {
        case 'Debugger.scriptParsed':
            scripts.set(message.params.scriptId, message.params.url);
            break;
        case 'Debugger.paused':
            pausedFrames = message.params.callFrames || [];
            if (!initialPauseHandled && message.params.reason === 'Break on start') {
                initialPauseHandled = true;
                cdp('Debugger.resume').catch(() => {});
                break;
            }
            emitEvent('stopped', {
                reason: message.params.reason || 'breakpoint',
                threadId: 1,
                allThreadsStopped: true,
            });
            break;
        case 'Debugger.resumed':
            emitEvent('continued', { threadId: 1, allThreadsContinued: true });
            break;
        case 'Runtime.consoleAPICalled':
            output(
                `${message.params.args.map((arg) => arg.value ?? arg.description ?? arg.type).join(' ')}\n`,
                'console'
            );
            break;
        case 'Runtime.exceptionThrown': {
            const details = message.params.exceptionDetails;
            output(`${details.exception?.description ?? details.text}\n`, 'stderr');
            break;
        }
        default:
            break;
    }
}

async function onCdpOpen() {
    try {
        await cdp('Runtime.enable');
        await cdp('Debugger.enable');
        cdpReady = true;

        for (const file of breakpoints.keys()) {
            await applyBreakpoints(file);
        }

        if (pendingLaunch) {
            respond(pendingLaunch, {});
            pendingLaunch = null;
        }
    } catch (error) {
        output(`[cdp] ${error}\n`, 'stderr');
    }
}

function connect(url) {
    socket = new WebSocket(url);
    socket.addEventListener('open', () => {
        onCdpOpen();
    });
    socket.addEventListener('message', (event) => {
        try {
            onCdpMessage(JSON.parse(typeof event.data === 'string' ? event.data : event.data.toString()));
        } catch (error) {
            output(`[cdp] ${error}\n`, 'stderr');
        }
    });
    socket.addEventListener('error', () => output('[cdp] websocket error\n', 'stderr'));
    socket.addEventListener('close', () => {
        cdpReady = false;
    });
}

function sourcePath(frame) {
    const url = frame.url || scripts.get(frame.location.scriptId) || '';
    if (url.startsWith('file://')) {
        try {
            return fileURLToPath(url);
        } catch {
            return url;
        }
    }
    return url;
}

function makeReference(objectId) {
    if (!objectId) {
        return 0;
    }
    const reference = nextVariableReference++;
    variableReferences.set(reference, objectId);
    return reference;
}

async function applyBreakpoints(file) {
    if (!cdpReady || !file) {
        return;
    }

    for (const id of breakpointIds.get(file) || []) {
        await cdp('Debugger.removeBreakpoint', { breakpointId: id }).catch(() => {});
    }

    const ids = [];
    for (const line of breakpoints.get(file) || []) {
        const result = await cdp('Debugger.setBreakpointByUrl', {
            lineNumber: line - 1,
            url: pathToFileURL(file).href,
        });
        if (result.breakpointId) {
            ids.push(result.breakpointId);
        }
    }
    breakpointIds.set(file, ids);
}

function launch(request) {
    const args = request.arguments || {};
    if (!args.program) {
        respondError(request, 'program is required');
        return;
    }

    const cwd = args.cwd || process.cwd();
    const program = path.resolve(cwd, args.program);
    pendingLaunch = request;

    debuggee = spawn(
        process.execPath,
        ['--inspect-brk=127.0.0.1:0', program, ...(args.args || [])],
        { cwd, env: { ...process.env, FORCE_COLOR: '0' } }
    );

    debuggee.stdout.on('data', (data) => output(data.toString(), 'stdout'));
    debuggee.stderr.on('data', (data) => {
        const text = data.toString();
        output(text, 'stderr');
        const match = /ws:\/\/[^\s]+/.exec(text);
        if (match && !socket) {
            connect(match[0]);
        }
        if (text.includes('Waiting for the debugger to disconnect')) {
            sendTerminated();
            if (socket) {
                socket.close();
            }
            setTimeout(() => {
                if (debuggee && debuggee.exitCode === null) {
                    debuggee.kill();
                }
            }, 500);
        }
    });
    debuggee.on('exit', (code) => {
        output(`\n[debuggee exited with ${code}]\n`, 'console');
        sendTerminated();
    });
}

async function handleRequest(request) {
    if (!request || request.type !== 'request') {
        return;
    }

    switch (request.command) {
        case 'initialize':
            respond(request, {
                supportsConfigurationDoneRequest: true,
                supportsEvaluateForHovers: true,
                supportsSetVariable: false,
            });
            emitEvent('initialized');
            break;
        case 'launch':
            launch(request);
            break;
        case 'configurationDone':
            respond(request);
            if (cdpReady) {
                await cdp('Runtime.runIfWaitingForDebugger').catch(() => {});
            }
            break;
        case 'setBreakpoints': {
            const source = request.arguments?.source || {};
            const file = source.path;
            const lines = (request.arguments?.breakpoints || []).map((item) => item.line);
            if (file) {
                breakpoints.set(file, lines);
                await applyBreakpoints(file);
            }
            respond(request, { breakpoints: lines.map((line) => ({ verified: true, line })) });
            break;
        }
        case 'setExceptionBreakpoints':
            respond(request);
            break;
        case 'threads':
            respond(request, { threads: [{ id: 1, name: 'main' }] });
            break;
        case 'stackTrace': {
            const frames = pausedFrames.map((frame, index) => ({
                id: index + 1,
                name: frame.functionName || '(anonymous)',
                source: { path: sourcePath(frame) },
                line: frame.location.lineNumber + 1,
                column: (frame.location.columnNumber || 0) + 1,
            }));
            respond(request, { stackFrames: frames, totalFrames: frames.length });
            break;
        }
        case 'scopes': {
            const frame = pausedFrames[request.arguments.frameId - 1];
            const scopes = frame
                ? frame.scopeChain.map((scope) => ({
                      name: scope.type,
                      variablesReference: makeReference(scope.object?.objectId),
                      expensive: false,
                  }))
                : [];
            respond(request, { scopes });
            break;
        }
        case 'variables': {
            const objectId = variableReferences.get(request.arguments.variablesReference);
            if (!objectId) {
                respond(request, { variables: [] });
                break;
            }
            const result = await cdp('Runtime.getProperties', { objectId, ownProperties: true });
            const variables = (result.result || [])
                .filter((property) => property.enumerable && property.value)
                .map((property) => ({
                    name: property.name,
                    value: property.value.description ?? String(property.value.value ?? ''),
                    type: property.value.type,
                    variablesReference: makeReference(property.value.objectId),
                }));
            respond(request, { variables });
            break;
        }
        case 'evaluate': {
            const frame = pausedFrames[request.arguments.frameId - 1];
            if (!frame) {
                respondError(request, 'no stopped frame');
                break;
            }
            const result = await cdp('Debugger.evaluateOnCallFrame', {
                callFrameId: frame.callFrameId,
                expression: request.arguments.expression,
            });
            respond(request, {
                result: result.result.description ?? String(result.result.value ?? ''),
                variablesReference: makeReference(result.result.objectId),
            });
            break;
        }
        case 'continue':
            await cdp('Debugger.resume');
            respond(request, { allThreadsContinued: true });
            break;
        case 'next':
            await cdp('Debugger.stepOver');
            respond(request);
            break;
        case 'stepIn':
            await cdp('Debugger.stepInto');
            respond(request);
            break;
        case 'stepOut':
            await cdp('Debugger.stepOut');
            respond(request);
            break;
        case 'pause':
            await cdp('Debugger.pause');
            respond(request);
            break;
        case 'disconnect':
            if (socket) {
                socket.close();
            }
            if (debuggee) {
                debuggee.kill();
            }
            respond(request);
            setTimeout(() => process.exit(0), 100);
            break;
        default:
            respond(request);
            break;
    }
}
