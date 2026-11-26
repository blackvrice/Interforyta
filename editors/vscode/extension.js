'use strict';

const vscode = require('vscode');
const path = require('node:path');
const {spawn} = require('node:child_process');
const {Designer} = require('./designer');

const selector = [{scheme: 'file', language: 'gxml'}, {scheme: 'file', language: 'gcss'}];
const triggers = ['<', ' ', '"', '{', ':', '.', '#', '('];
const headerEnd = Buffer.from('\r\n\r\n');
const maximumResponse = 4 * 1024 * 1024;

class Pipe {
    constructor(python, server, output, diagnostics, stopped) {
        this.diagnostics = diagnostics;
        this.stopped = stopped;
        this.pending = new Map();
        this.lastId = 0;
        this.buffer = Buffer.alloc(0);
        this.child = spawn(python, ['-E', '-s', '-B', server], {
            cwd: path.dirname(server),
            windowsHide: true,
            stdio: ['pipe', 'pipe', 'pipe']
        });
        this.child.stdout.on('data', chunk => {
            try {
                this.read(chunk);
            } catch (error) {
                this.fail(error);
                this.child.kill();
            }
        });
        this.child.stderr.on('data', chunk => output.append(chunk.toString()));
        this.child.stdin.on('error', error => this.fail(error));
        this.child.on('error', error => this.fail(error));
        this.child.on('exit', (code, signal) =>
            this.fail(new Error(`Language server exited (${code ?? signal})`)));
    }

    fail(error) {
        if (this.failure) return;
        this.failure = error;
        for (const pending of this.pending.values()) pending.reject(error);
        this.pending.clear();
        if (!this.closing) this.stopped(error);
    }

    read(chunk) {
        this.buffer = Buffer.concat([this.buffer, chunk]);
        for (;;) {
            const end = this.buffer.indexOf(headerEnd);
            if (end === -1 && this.buffer.length <= 8192) return;
            if (end < 0 || end > 8192) throw new Error('Invalid language server header');
            const header = this.buffer.subarray(0, end).toString('ascii');
            const length = /^Content-Length: ([0-9]+)$/im.exec(header);
            const size = length ? Number(length[1]) : 0;
            if (!size || size > maximumResponse) throw new Error('Invalid language server response length');
            const body = end + headerEnd.length;
            if (this.buffer.length < body + size) return;
            const message = JSON.parse(this.buffer.subarray(body, body + size).toString('utf8'));
            this.buffer = this.buffer.subarray(body + size);
            if (message.method === 'textDocument/publishDiagnostics') {
                this.diagnostics(message.params);
            } else if (this.pending.has(message.id)) {
                const pending = this.pending.get(message.id);
                this.pending.delete(message.id);
                if (message.error) pending.reject(new Error(message.error.message));
                else pending.resolve(message.result);
            }
        }
    }

    send(message) {
        if (this.failure) throw this.failure;
        const body = Buffer.from(JSON.stringify({jsonrpc: '2.0', ...message}), 'utf8');
        this.child.stdin.write(Buffer.concat([Buffer.from(`Content-Length: ${body.length}\r\n\r\n`), body]));
    }

    notify(method, params) {
        this.send({method, params});
    }

    request(method, params) {
        const id = ++this.lastId;
        return new Promise((resolve, reject) => {
            this.pending.set(id, {resolve, reject});
            try {
                this.send({id, method, params});
            } catch (error) {
                this.pending.delete(id);
                reject(error);
            }
        });
    }

    async stop() {
        if (this.closing || this.failure) return;
        this.closing = true;
        const timeout = setTimeout(() => this.child.kill(), 1500);
        this.child.once('exit', () => clearTimeout(timeout));
        try {
            await this.request('shutdown', null);
            this.notify('exit', null);
            this.child.stdin.end();
        } catch {
            this.child.kill();
        }
    }
}

function range(value) {
    return new vscode.Range(value.start.line, value.start.character, value.end.line, value.end.character);
}

function matches(document) {
    return vscode.languages.match(selector, document) !== 0;
}

function text(document) {
    return document.getText().slice(0, 65537);
}

function identity(document) {
    return {uri: document.uri.toString(), version: document.version};
}

let pipe;

function activate(context) {
    const output = vscode.window.createOutputChannel('GraphicsUI');
    const diagnostics = vscode.languages.createDiagnosticCollection('graphicsui');
    context.subscriptions.push(output, diagnostics);
    const script = path.resolve(context.extensionPath, '..', '..', 'tools', 'gxml_lsp.py');
    const python = process.env.GRAPHICS_UI_PYTHON || vscode.workspace.getConfiguration('graphicsUI').get('pythonPath', 'python');
    const report = error => output.appendLine(error.message);
    const publish = message => {
        const document = vscode.workspace.textDocuments.find(item => item.uri.toString() === message.uri);
        if (document && message.version !== undefined && document.version !== message.version) return;
        const uri = vscode.Uri.parse(message.uri);
        if (!message.diagnostics.length) {
            diagnostics.delete(uri);
            return;
        }
        diagnostics.set(uri, message.diagnostics.map(item => {
            const entry = new vscode.Diagnostic(range(item.range), item.message, item.severity - 1);
            entry.source = item.source;
            entry.code = item.code;
            return entry;
        }));
    };
    const connection = pipe = new Pipe(python, script, output, publish, error => {
        diagnostics.clear();
        report(error);
        void vscode.window.showErrorMessage('GraphicsUI language server stopped. See the GraphicsUI Output channel.');
    });
    const ready = connection.request('initialize', {
        processId: process.pid, capabilities: {general: {positionEncodings: ['utf-16']}},
        workspaceFolders: (vscode.workspace.workspaceFolders || []).map(folder => ({uri: folder.uri.toString(), name: folder.name}))
    }).then(() => connection.notify('initialized', {}));
    ready.catch(report);
    const designers = new Map();
    const request = async (method, params) => {
        await ready;
        return connection.request(method, params);
    };
    const notify = (method, params) => {
        void ready.then(() => {
            connection.notify(method, params);
            for (const view of designers.values()) view.schedule();
        }).catch(report);
    };
    const query = (method, uri, position) => request(method, {textDocument: {uri: uri.toString()}, position});
    const open = document => {
        if (matches(document)) notify('textDocument/didOpen', {textDocument: {...identity(document),
            languageId: document.languageId, text: text(document)}});
    };
    context.subscriptions.push(vscode.workspace.onDidOpenTextDocument(open));
    context.subscriptions.push(vscode.workspace.onDidChangeTextDocument(({document, contentChanges}) => {
        if (matches(document) && contentChanges.length) notify('textDocument/didChange', {
            textDocument: identity(document), contentChanges: [{text: text(document)}]
        });
    }));
    context.subscriptions.push(vscode.workspace.onDidCloseTextDocument(document => {
        if (matches(document)) notify('textDocument/didClose', {textDocument: identity(document)});
    }));
    const watcher = vscode.workspace.createFileSystemWatcher('**/*.{gxml,gcss,json}');
    context.subscriptions.push(watcher);
    for (const [event, type] of [[watcher.onDidCreate, 1], [watcher.onDidChange, 2], [watcher.onDidDelete, 3]]) {
        context.subscriptions.push(event(uri => notify('workspace/didChangeWatchedFiles', {changes: [{uri: uri.toString(), type}]})));
    }
    for (const document of vscode.workspace.textDocuments) open(document);
    context.subscriptions.push(vscode.languages.registerCompletionItemProvider(selector, {
        async provideCompletionItems(document, position) {
            return (await query('textDocument/completion', document.uri, position)).map(item => {
                const entry = new vscode.CompletionItem(item.label, item.kind - 1);
                entry.insertText = item.textEdit.newText;
                entry.range = range(item.textEdit.range);
                return entry;
            });
        }
    }, ...triggers));
    context.subscriptions.push(vscode.languages.registerHoverProvider(selector, {
        async provideHover(document, position) {
            const result = await query('textDocument/hover', document.uri, position);
            return result ? new vscode.Hover(new vscode.MarkdownString(result.contents.value)) : undefined;
        }
    }));
    context.subscriptions.push(vscode.languages.registerDefinitionProvider(selector, {
        async provideDefinition(document, position) {
            const result = await query('textDocument/definition', document.uri, position);
            return result ? new vscode.Location(vscode.Uri.parse(result.uri), range(result.range)) : undefined;
        }
    }));
    const openDesigner = async uri => {
        const document = uri ? await vscode.workspace.openTextDocument(uri) : vscode.window.activeTextEditor?.document;
        if (!document || document.languageId !== 'gxml' || document.uri.scheme !== 'file') {
            throw new Error('Open a GXML file to use the Designer.');
        }
        const key = document.uri.toString();
        const previous = designers.get(key);
        if (previous) {
            previous.panel.reveal(undefined, true);
            return previous;
        }
        const view = new Designer(context, document.uri, request, () => designers.delete(key));
        context.subscriptions.push(view.panel);
        designers.set(key, view);
        return view;
    };
    context.subscriptions.push(vscode.commands.registerCommand('graphicsui.openDesigner', async () => {
        try {
            await openDesigner();
        } catch (error) {
            void vscode.window.showErrorMessage(error.message);
        }
    }));
    context.subscriptions.push(vscode.window.onDidChangeTextEditorSelection(({textEditor}) => {
        designers.get(textEditor.document.uri.toString())?.selectSource(textEditor);
    }));
    return {documentIr: uri => query('graphicsUI/documentIr', uri), openDesigner};
}

async function deactivate() {
    if (pipe) await pipe.stop();
}

module.exports = {activate, deactivate};
