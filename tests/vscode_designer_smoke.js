'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs/promises');
const vscode = require('vscode');

async function until(check, description) {
    const deadline = Date.now() + 16000;
    while (Date.now() < deadline) {
        const result = check();
        if (result) return result;
        await new Promise(resolve => setTimeout(resolve, 60));
    }
    throw new Error(`Timed out: ${description}`);
}

async function replace(document, text) {
    const edit = new vscode.WorkspaceEdit();
    edit.replace(document.uri, new vscode.Range(document.positionAt(0), document.positionAt(document.getText().length)), text);
    assert.equal(await vscode.workspace.applyEdit(edit), true);
}

function rendered(designer, predicate) {
    const {state, rendered: paint} = designer;
    if (!state.waiting && state.view && paint?.revision === state.view.revision && paint.stale === state.stale &&
        predicate(state.view, paint, state)) return state.view;
    return undefined;
}

async function run() {
    const [{uri: folder}] = vscode.workspace.workspaceFolders;
    const xml = await vscode.workspace.openTextDocument(vscode.Uri.joinPath(folder, 'core-settings.gxml'));
    const css = await vscode.workspace.openTextDocument(vscode.Uri.joinPath(folder, 'core-settings.gcss'));
    const plugin = vscode.extensions.getExtension('blackvrice.graphicsui');
    const service = await plugin.activate();
    const editor = await vscode.window.showTextDocument(xml, vscode.ViewColumn.One);
    await vscode.commands.executeCommand('graphicsui.openDesigner');
    const designer = await service.openDesigner(xml.uri);
    const normal = (_, __, state) => !state.stale;
    const first = await until(() => rendered(designer, normal), `initial Webview frame (${designer.state.message})`);
    const basePaint = designer.rendered;
    assert.deepEqual([basePaint.width, basePaint.height, basePaint.boxes], [280, 128, 10]);
    assert.deepEqual(basePaint.firstPixel, [24, 32, 48, 255]);

    const originalXml = xml.getText();
    const position = xml.positionAt(originalXml.indexOf('<Button id="save"') + 2);
    editor.selection = new vscode.Selection(position, position);
    await until(() => designer.rendered?.selected === 'save', 'source caret selected Save in the Webview');
    const editedLabel = '한글 & "미리보기"';
    assert.deepEqual(await designer.apply(first.revision, {
        kind: 'markup', id: designer.rendered.selected, property: 'text', value: editedLabel
    }), {ok: true});
    const changed = await until(() => rendered(designer, view => view.frame.draws.some(item => item.text === editedLabel)),
        'GXML Inspector patch reached the Core Canvas');
    const editedXml = originalXml.replace('{Resource save-label}', '한글 &amp; &quot;미리보기&quot;');
    assert.equal(xml.getText(), editedXml);
    assert.equal(designer.rendered.selected, 'save');
    assert.equal((await designer.apply(first.revision, {kind: 'markup', id: 'settings', property: 'width', value: '320'})).ok, false);
    const rejected = await designer.apply(changed.revision, {kind: 'markup', id: 'settings', property: 'width', value: '-1'});
    assert.equal(rejected.ok, false);
    assert.equal(xml.getText(), editedXml);

    await vscode.window.showTextDocument(xml, vscode.ViewColumn.One);
    await vscode.commands.executeCommand('undo');
    await until(() => xml.getText() === originalXml, 'source Undo');
    await until(() => rendered(designer, view => view.sha256 === first.sha256), 'Undo restored the Canvas');
    await vscode.commands.executeCommand('redo');
    await until(() => xml.getText() === editedXml, 'source Redo');
    await until(() => rendered(designer, view => view.sha256 === changed.sha256), 'Redo restored the edited Canvas');

    const previousCss = css.getText();
    const root = designer.state.view.rules.find(rule => rule.selector.trim() === ':root');
    assert.deepEqual(await designer.apply(designer.state.view.revision, {
        kind: 'style', index: root.index, property: 'background-color', value: '#123456'
    }), {ok: true});
    const styled = await until(() => rendered(designer, (_, paint) => paint.firstPixel.join(',') === '18,52,86,255'),
        'GCSS Inspector patch reached Canvas pixels');
    const editedCss = previousCss.replace('background-color: var(--surface);', 'background-color: #123456;');
    assert.equal(css.getText(), editedCss);
    await replace(css, 'Button { unknown-property: 0; }');
    const retained = await until(() => rendered(designer, (view, _, state) => state.stale && view.revision === styled.revision),
        'invalid source retained the last Canvas');
    assert.equal(retained.sha256, styled.sha256);
    assert.deepEqual(designer.rendered.firstPixel, [18, 52, 86, 255]);
    assert.match(designer.state.message, /unknown-property/);
    await replace(css, editedCss);
    const recovered = await until(() => rendered(designer, (view, _, state) => !state.stale && view.revision !== styled.revision),
        'valid source recovered the Canvas');
    assert.equal(recovered.sha256, styled.sha256);

    const executable = process.env.GRAPHICS_UI_PREVIEW;
    assert.ok(executable);
    const runtimeCss = editedCss.replace('#123456', '#234567');
    try {
        process.env.GRAPHICS_UI_PREVIEW = executable + '.missing';
        await replace(css, runtimeCss);
        await until(() => rendered(designer, (view, _, state) => state.stale && view.revision === recovered.revision),
            'failed native renderer retained the Canvas');
        assert.deepEqual(designer.rendered.firstPixel, [18, 52, 86, 255]);
    } finally {
        process.env.GRAPHICS_UI_PREVIEW = executable;
    }
    await replace(css, runtimeCss + '\n/* retry Preview */');
    const nativeRecovery = await until(() => rendered(designer, (_, paint) => !paint.stale &&
        paint.firstPixel.join(',') === '35,69,103,255'), 'native renderer recovered and painted a new Canvas');

    const report = {result: 'passed', editor: 'Visual Studio Code', version: vscode.version,
        canvas: [basePaint.width, basePaint.height], hierarchyNodes: basePaint.boxes, selectedFromSource: 'save',
        selectedAfterEdit: designer.rendered.selected, initialPixel: basePaint.firstPixel, editedPixel: [18, 52, 86, 255],
        markupPatch: 'single-range with escaped Unicode', stylePatch: 'single declaration',
        undoRedo: 'source and Canvas verified', staleAndInvalidPatches: 'rejected',
        invalidBuffer: 'last valid Canvas retained; valid buffer recovered', initialIR: first.sha256, recoveredIR: recovered.sha256,
        nativeRendererFailure: 'last valid Canvas retained; native rendering recovered',
        nativeRecoveryPixel: designer.rendered.firstPixel, nativeRecoveryIR: nativeRecovery.sha256};
    if (process.env.GRAPHICS_UI_VSCODE_REPORT) await fs.writeFile(process.env.GRAPHICS_UI_VSCODE_REPORT,
        JSON.stringify(report, null, 2) + '\n', 'utf8');
    console.log(JSON.stringify(report));
    designer.panel.dispose();
}

module.exports = {run};
