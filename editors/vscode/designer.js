'use strict';

const vscode = require('vscode');
const {spawn} = require('node:child_process');
const {randomBytes} = require('node:crypto');
const {existsSync} = require('node:fs');
const path = require('node:path');

function sourceRange(value) {
    return new vscode.Range(value.start.line, value.start.character, value.end.line, value.end.character);
}

function executable(context) {
    const configured = process.env.GRAPHICS_UI_PREVIEW ||
        vscode.workspace.getConfiguration('graphicsUI').get('previewExecutable');
    if (configured) return configured;
    const directory = path.resolve(context.extensionPath, '..', '..', 'out', 'gxml-design', 'prototypes', 'gxml');
    const name = process.platform === 'win32' ? 'gui_gxml_designer_preview.exe' : 'gui_gxml_designer_preview';
    return [path.join(directory, 'Release', name), path.join(directory, name)].find(existsSync);
}

function render(exe, artifact, signal) {
    return new Promise((resolve, reject) => {
        const worker = spawn(exe, [], {windowsHide: true, stdio: ['pipe', 'pipe', 'pipe'], signal});
        const chunks = [];
        let size = 0;
        let errorText = '';
        const timeout = setTimeout(() => worker.kill(), 8000);
        worker.once('error', reject);
        worker.stdin.on('error', reject);
        worker.stdout.on('data', chunk => {
            size += chunk.length;
            if (size <= 4 * 1024 * 1024) chunks.push(chunk);
            else worker.kill();
        });
        worker.stderr.on('data', chunk => {
            errorText = (errorText + chunk.toString()).slice(0, 2048);
        });
        worker.once('close', code => {
            clearTimeout(timeout);
            if (code !== 0) return reject(new Error(errorText.trim() || 'The Core Preview process did not return a frame.'));
            try {
                resolve(JSON.parse(Buffer.concat(chunks).toString('utf8')));
            } catch (error) {
                reject(error);
            }
        });
        worker.stdin.end(Buffer.from(artifact, 'base64'));
    });
}

function page(webview, assets) {
    const nonce = randomBytes(16).toString('base64');
    const script = webview.asWebviewUri(vscode.Uri.joinPath(assets, 'designer.js'));
    const style = webview.asWebviewUri(vscode.Uri.joinPath(assets, 'designer.css'));
    return `<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src ${webview.cspSource}; script-src 'nonce-${nonce}'">
<link rel="stylesheet" href="${style}"><title>GraphicsUI Designer</title></head>
<body>
<header><h1>GraphicsUI Designer</h1><div id="status" role="status">Preparing Preview…</div></header>
<main>
  <aside><h2>Hierarchy</h2><ol id="tree" aria-label="Component hierarchy"></ol></aside>
  <section class="workspace"><h2>Canvas</h2><div id="canvas-area"><canvas id="canvas" aria-label="Core layout preview"></canvas></div></section>
  <aside>
    <h2>Inspector</h2><p id="selection"></p>
    <button id="definition" type="button">Open GXML source</button>
    <form id="markup" aria-label="GXML property">
      <label>Property<select name="property"></select></label><label>Value<input name="value"></label>
      <button type="submit">Apply GXML</button>
    </form>
    <h2>GCSS</h2>
    <form id="style" aria-label="GCSS declaration">
      <label>Rule<select name="rule"></select></label>
      <label>Property<select name="property"></select></label><label>Value<input name="value"></label>
      <button type="submit">Apply GCSS</button><button id="rule-source" type="button">Open GCSS source</button>
    </form>
    <div id="diagnostic" role="alert"></div>
  </aside>
</main>
<script nonce="${nonce}" src="${script}"></script></body></html>`;
}

class Designer {
    constructor(context, uri, request, onClose) {
        this.context = context;
        this.uri = uri;
        this.request = (method, extra) => request('graphicsUI/' + method, {textDocument: {uri: uri.toString()}, ...extra});
        this.state = {view: null, waiting: true, stale: false, message: ''};
        this.epoch = 0;
        const assets = vscode.Uri.joinPath(context.extensionUri, 'media');
        this.panel = vscode.window.createWebviewPanel('graphicsui.designer', `Designer · ${path.basename(uri.fsPath)}`,
            {viewColumn: vscode.ViewColumn.Beside, preserveFocus: true},
            {enableScripts: true, retainContextWhenHidden: true, localResourceRoots: [assets]});
        this.panel.webview.onDidReceiveMessage(message => {
            void this.receive(message).catch(error => this.error(error));
        });
        this.panel.onDidDispose(() => {
            this.closed = true;
            clearTimeout(this.timer);
            this.controller?.abort();
            onClose();
        });
        this.panel.webview.html = page(this.panel.webview, assets);
        this.schedule();
    }

    publish() {
        if (!this.closed) void this.panel.webview.postMessage({type: 'state', ...this.state});
    }

    schedule() {
        if (this.closed) return;
        const epoch = ++this.epoch;
        clearTimeout(this.timer);
        this.controller?.abort();
        this.state = {...this.state, waiting: true, message: ''};
        this.publish();
        this.timer = setTimeout(() => void this.refresh(epoch), 100);
    }

    async refresh(epoch) {
        try {
            const snapshot = await this.request('designSnapshot');
            if (this.closed || epoch !== this.epoch) return;
            if (!snapshot.ready) throw new Error(snapshot.diagnostics[0]?.message || 'The source has no valid Core Preview.');
            const {artifact, ...document} = snapshot;
            let frame = this.state.view?.sha256 === document.sha256 ? this.state.view.frame : null;
            if (!frame) {
                const exe = executable(this.context);
                if (!exe) throw new Error('Build gui_gxml_designer_preview or set GraphicsUI: Preview Executable.');
                this.controller = new AbortController();
                frame = await render(exe, artifact, this.controller.signal);
            }
            if (this.closed || epoch !== this.epoch) return;
            this.state = {view: {...document, frame}, waiting: false, stale: false, message: ''};
            this.publish();
        } catch (error) {
            if (!this.closed && epoch === this.epoch) {
                this.state = {...this.state, waiting: false, stale: true, message: error.message};
                this.publish();
            }
        }
    }

    error(error) {
        this.state = {...this.state, message: error.message};
        this.publish();
    }

    selectSource(editor) {
        if (this.state.waiting || this.state.stale || !this.state.view) return;
        const uri = editor.document.uri.toString();
        const matches = this.state.view.nodes.filter(node => node.definition.uri === uri &&
            sourceRange(node.definition.range).contains(editor.selection.active));
        const selected = matches.find(node => node.id === this.rendered?.selected) || matches[0];
        if (selected) void this.panel.webview.postMessage({type: 'select', id: selected.id});
    }

    async apply(expectedRevision, edit) {
        if (this.applying) return {ok: false, message: 'A source edit is already being applied.'};
        this.applying = true;
        try {
            return await this.applyCurrent(expectedRevision, edit);
        } finally {
            this.applying = false;
        }
    }

    async applyCurrent(expectedRevision, edit) {
        const epoch = this.epoch;
        if (this.state.waiting || this.state.stale || expectedRevision !== this.state.view?.revision) {
            return {ok: false, message: 'Wait for the current Preview before editing.'};
        }
        const result = await this.request('designPatch', {expectedRevision, edit});
        if (!result.ok) return result;
        if (this.closed || epoch !== this.epoch) return {ok: false, message: 'The document changed before the edit was applied.'};
        const document = await vscode.workspace.openTextDocument(vscode.Uri.parse(result.uri));
        if (this.closed || (result.version !== null && document.version !== result.version) || document.getText() !== result.before) {
            return {ok: false, message: 'The source buffer changed before the edit was applied.'};
        }
        const changes = new vscode.WorkspaceEdit();
        changes.replace(document.uri, sourceRange(result.edit.range), result.edit.newText);
        return await vscode.workspace.applyEdit(changes) ? {ok: true} : {ok: false, message: 'The editor rejected the source edit.'};
    }

    async receive(message) {
        if (message.type === 'ready') this.publish();
        else if (message.type === 'rendered' && message.revision === this.state.view?.revision) this.rendered = message;
        else if (message.type === 'edit') {
            const result = await this.apply(message.revision, message.edit);
            if (!result.ok) this.error(new Error(result.message));
        } else if (message.type === 'source' && this.state.view && !this.state.waiting && !this.state.stale) {
            const target = message.kind === 'style' ? this.state.view.rules[message.index]?.source :
                this.state.view.nodes.find(node => node.id === message.id)?.definition;
            if (target) await vscode.window.showTextDocument(vscode.Uri.parse(target.uri),
                {viewColumn: vscode.ViewColumn.One, selection: sourceRange(target.range)});
        }
    }
}

module.exports = {Designer};
