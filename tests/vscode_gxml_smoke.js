'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs/promises');
const vscode = require('vscode');

async function until(predicate, description) {
    const deadline = Date.now() + 15000;
    while (Date.now() < deadline) {
        const value = await predicate();
        if (value) return value;
        await new Promise(resolve => setTimeout(resolve, 60));
    }
    throw new Error(`Timed out: ${description}`);
}

function at(document, token, advance = 0) {
    const offset = document.getText().indexOf(token);
    assert.notEqual(offset, -1, token);
    return document.positionAt(offset + advance);
}

async function replace(document, text) {
    const edit = new vscode.WorkspaceEdit();
    edit.replace(document.uri, new vscode.Range(new vscode.Position(0, 0), document.positionAt(document.getText().length)), text);
    assert.equal(await vscode.workspace.applyEdit(edit), true);
}

function problems(document, code) {
    return vscode.languages.getDiagnostics(document.uri).filter(item => item.source === 'GraphicsUI' && item.code === code);
}

async function run() {
    const [{uri: folder}] = vscode.workspace.workspaceFolders;
    const xml = await vscode.workspace.openTextDocument(vscode.Uri.joinPath(folder, 'core-settings.gxml'));
    const css = await vscode.workspace.openTextDocument(vscode.Uri.joinPath(folder, 'core-settings.gcss'));
    const model = vscode.Uri.joinPath(folder, 'registered.model.json');
    const plugin = vscode.extensions.getExtension('blackvrice.graphicsui');
    assert.ok(plugin);
    const api = await plugin.activate();
    assert.deepEqual([xml.languageId, css.languageId], ['gxml', 'gcss']);
    const baseline = await until(() => api.documentIr(xml.uri), 'initial compiled document');
    assert.equal(baseline.documentId, 'settings');
    assert.equal(baseline.nodes.length, 10);
    assert.equal(baseline.nodes.find(node => node.id === 'summary/status').uses.length, 2);

    const commands = await vscode.commands.executeCommand('vscode.executeCompletionItemProvider',
        xml.uri, at(xml, 'onChange="set_username"', 'onChange="set_'.length));
    assert.ok(commands.items.some(item => item.label === 'set_username'));
    const properties = await vscode.commands.executeCommand('vscode.executeCompletionItemProvider',
        css.uri, at(css, 'background-color', 'back'.length));
    assert.ok(properties.items.some(item => item.label === 'background-color'));
    const hover = await vscode.commands.executeCommand('vscode.executeHoverProvider', css.uri, at(css, 'padding', 2));
    assert.ok(hover.some(item => item.contents.some(content => (content.value || content).includes('GCSS padding'))));
    const binding = await vscode.commands.executeCommand('vscode.executeDefinitionProvider',
        xml.uri, at(xml, '{Binding status}', '{Binding st'.length));
    assert.ok(binding.some(item => (item.uri || item.targetUri).fsPath === model.fsPath));
    const id = await vscode.commands.executeCommand('vscode.executeDefinitionProvider', css.uri, at(css, '#username', 4));
    assert.ok(id.some(item => (item.uri || item.targetUri).fsPath === xml.uri.fsPath));

    const goodStyle = css.getText();
    const invalidStyle = '/* 한글🙂 */ Button { unknown-property: 0; }';
    await replace(css, invalidStyle);
    const [cssDiagnostic] = await until(() => {
        const found = problems(css, 'E_GCSS');
        return found.length ? found : undefined;
    }, 'unsaved GCSS diagnostic');
    assert.equal(cssDiagnostic.range.start.character, invalidStyle.indexOf('unknown-property'));
    assert.equal(await api.documentIr(xml.uri), null);
    await replace(css, goodStyle);
    await until(() => !problems(css, 'E_GCSS').length, 'clear GCSS diagnostic');
    const restored = await until(() => api.documentIr(xml.uri), 'recovered IR');
    assert.equal(restored.sha256, baseline.sha256);

    const originalModel = await fs.readFile(model.fsPath);
    try {
        const editedModel = JSON.parse(originalModel);
        editedModel.commands.save.argument = 'text';
        await fs.writeFile(model.fsPath, JSON.stringify(editedModel), 'utf8');
        await until(() => problems(xml, 'E_TYPE').length, 'file watcher revalidated the command signature');
        assert.equal(await api.documentIr(xml.uri), null);
    } finally {
        await fs.writeFile(model.fsPath, originalModel);
    }
    await until(() => !problems(xml, 'E_TYPE').length, 'file watcher cleared the command error');
    const final = await until(() => api.documentIr(xml.uri), 'watcher restored valid IR');
    assert.equal(final.sha256, baseline.sha256);

    const report = {result: 'passed', editor: 'Visual Studio Code', version: vscode.version,
        languages: [xml.languageId, css.languageId], completion: ['typed command', 'style property'],
        hover: 'GCSS property', definitions: ['model field', 'GXML id'], utf16DiagnosticColumn: cssDiagnostic.range.start.character,
        externalModelWatch: 'revalidated and cleared', nodes: final.nodes.length, irSha256: final.sha256};
    if (process.env.GRAPHICS_UI_VSCODE_REPORT) await fs.writeFile(process.env.GRAPHICS_UI_VSCODE_REPORT,
        JSON.stringify(report, null, 2) + '\n', 'utf8');
    console.log(JSON.stringify(report));
}

module.exports = {run};
