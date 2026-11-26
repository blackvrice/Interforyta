'use strict';

const host = acquireVsCodeApi();
const canvas = document.getElementById('canvas');
const paint = canvas.getContext('2d');
const tree = document.getElementById('tree');
const markup = document.getElementById('markup');
const style = document.getElementById('style');
const ruleSelect = style.elements.namedItem('rule');
const markupProperty = markup.elements.namedItem('property');
const markupValue = markup.elements.namedItem('value');
const styleProperty = style.elements.namedItem('property');
const styleValue = style.elements.namedItem('value');
let state = {view: null, waiting: true};
let selection;
let firstPixel = [];

function color([r, g, b, a]) {
    return `rgba(${r},${g},${b},${a / 255})`;
}

function redraw(frame) {
    const [left, top, width, height] = frame.canvas;
    canvas.width = Math.max(1, Math.ceil(width));
    canvas.height = Math.max(1, Math.ceil(height));
    paint.translate(-left, -top);
    for (const command of frame.draws) {
        paint.save();
        paint.beginPath();
        paint.rect(...command.clip);
        paint.clip();
        paint.fillStyle = color(command.rgba);
        if ('text' in command) {
            paint.font = `${command.em}px sans-serif`;
            paint.textBaseline = 'top';
            paint.fillText(command.text, command.bounds[0], command.bounds[1]);
        } else {
            paint.fillRect(...command.bounds);
        }
        paint.restore();
    }
    firstPixel = Array.from(paint.getImageData(0, 0, 1, 1).data);
    const selected = frame.boxes.find(box => box.id === selection);
    if (selected) {
        paint.lineWidth = 1.5;
        paint.strokeStyle = getComputedStyle(document.documentElement).getPropertyValue('--vscode-focusBorder').trim() || '#007acc';
        paint.strokeRect(...selected.hit);
    }
}

function choose(select, entries, preferred = select.value) {
    select.replaceChildren(...entries.map(([value, label]) => new Option(label, value)));
    if (entries.some(([value]) => value === preferred)) select.value = preferred;
}

function currentNode() {
    return state.view?.nodes.find(node => node.id === selection);
}

function currentRule() {
    return state.view?.rules.find(rule => String(rule.index) === ruleSelect.value);
}

function enabled(form, value) {
    for (const control of form.elements) control.disabled = !value;
}

function markupFields() {
    const node = currentNode();
    choose(markupProperty, Object.keys(node?.properties || {}).map(name => [name, name]));
    markupValue.value = node?.properties[markupProperty.value] ?? '';
    enabled(markup, !!node && !!markupProperty.value && !state.waiting && !state.stale);
}

function styleFields() {
    const rule = currentRule();
    choose(styleProperty, Object.keys(rule?.properties || {}).map(name => [name, name]));
    styleValue.value = rule?.properties[styleProperty.value] ?? '';
    enabled(style, !!rule && !!styleProperty.value && !state.waiting && !state.stale);
}

function display() {
    document.getElementById('status').textContent = state.waiting ? 'Updating Preview…' :
        state.stale ? (state.view ? 'Last valid Preview' : 'Preview unavailable') : 'Preview up to date';
    document.getElementById('diagnostic').textContent = state.message || '';
    const nodes = state.view?.nodes || [];
    if (!nodes.some(node => node.id === selection)) selection = nodes[0]?.id;
    const depth = [];
    tree.replaceChildren(...nodes.map(node => {
        const level = node.parent === null ? 0 : depth[node.parent] + 1;
        depth.push(level);
        const row = document.createElement('li');
        row.style.paddingInlineStart = Math.min(level, 8) * 8 + 'px';
        const button = document.createElement('button');
        button.type = 'button';
        button.textContent = `${node.kind} · ${node.id}`;
        button.setAttribute('aria-pressed', String(selection === node.id));
        button.addEventListener('click', () => {
            selection = node.id;
            display();
            acknowledge();
            tree.querySelector('[aria-pressed=true]')?.focus();
        });
        row.append(button);
        return row;
    }));
    const node = currentNode();
    document.getElementById('selection').textContent = node ? node.id + (node.shared ? ' · Shared template definition' : '') : '';
    document.getElementById('definition').disabled = !node || state.waiting || state.stale;
    choose(ruleSelect, (state.view?.rules || []).map(rule => [String(rule.index), rule.selector]));
    markupFields();
    styleFields();
    canvas.hidden = !state.view;
    if (state.view) redraw(state.view.frame);
}

canvas.addEventListener('click', event => {
    if (!state.view) return;
    const rect = canvas.getBoundingClientRect();
    if (!rect.width || !rect.height) return;
    const frame = state.view.frame;
    const x = (event.clientX - rect.left) * canvas.width / rect.width + frame.canvas[0];
    const y = (event.clientY - rect.top) * canvas.height / rect.height + frame.canvas[1];
    const hit = frame.boxes.findLast(({hit: [left, top, width, height]}) =>
        x >= left && x < left + width && y >= top && y < top + height);
    if (hit) {
        selection = hit.id;
        display();
        acknowledge();
    }
});
ruleSelect.addEventListener('change', styleFields);
markupProperty.addEventListener('change', () => { markupValue.value = currentNode()?.properties[markupProperty.value] ?? ''; });
styleProperty.addEventListener('change', () => { styleValue.value = currentRule()?.properties[styleProperty.value] ?? ''; });
markup.addEventListener('submit', event => {
    event.preventDefault();
    host.postMessage({type: 'edit', revision: state.view.revision,
        edit: {kind: 'markup', id: selection, property: markupProperty.value, value: markupValue.value}});
});
style.addEventListener('submit', event => {
    event.preventDefault();
    host.postMessage({type: 'edit', revision: state.view.revision,
        edit: {kind: 'style', index: Number(ruleSelect.value), property: styleProperty.value, value: styleValue.value}});
});
document.getElementById('definition').addEventListener('click', () => host.postMessage({type: 'source', kind: 'markup', id: selection}));
document.getElementById('rule-source').addEventListener('click', () =>
    host.postMessage({type: 'source', kind: 'style', index: Number(ruleSelect.value)}));
function acknowledge() {
    if (state.view) host.postMessage({type: 'rendered', revision: state.view.revision, boxes: tree.children.length,
        width: canvas.width, height: canvas.height, firstPixel, stale: !!state.stale, selected: selection});
}

window.addEventListener('message', ({data}) => {
    if (data.type === 'state') state = data;
    else if (data.type === 'select' && state.view?.nodes.some(node => node.id === data.id)) selection = data.id;
    else return;
    display();
    acknowledge();
});
display();
host.postMessage({type: 'ready'});
