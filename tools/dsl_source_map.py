"""Seal generated DSL source maps and translate native compiler diagnostics without inventing columns."""
import argparse
import json
from pathlib import Path
import re
import sys

import run_experiment as runner


def require(condition, message):
    if not condition:
        raise ValueError(message)


def write_changed(path, data):
    content = json.dumps(data, ensure_ascii=False, indent=2, allow_nan=False) + '\n'
    if not path.exists() or path.read_text(encoding='utf-8') != content:
        path.write_text(content, encoding='utf-8', newline='\n')


def seal(header, sources, output):
    source_files = {}
    for path in sources:
        path = path.resolve(strict=True)
        require(path.name not in source_files, 'DSL map has duplicate source filenames')
        source_files[path.name] = dict(path=str(path), sha256=runner.sha256(path))
    lines = header.read_text(encoding='utf-8').splitlines()
    entries = []
    for index, line in enumerate(lines):
        if not line.startswith('// gui-map '):
            continue
        entry = json.loads(line[len('// gui-map '):])
        require(set(entry) in ({'source_file', 'source_line', 'source_column', 'context'},
                              {'source_file', 'source_line', 'source_column', 'context', 'component_calls'}), 'DSL map marker fields differ')
        require(entry['source_file'] in source_files, 'DSL map references unknown source')
        require(all(type(entry[key]) is int and entry[key] > 0 for key in ('source_line', 'source_column')), 'DSL map source position invalid')
        raw_lines = Path(source_files[entry['source_file']]['path']).read_bytes().splitlines()
        require(entry['source_line'] <= len(raw_lines), 'DSL map source line outside file')
        require(entry['source_column'] <= len(raw_lines[entry['source_line'] - 1]) + 1, 'DSL map source byte column outside line')
        if 'component_calls' in entry:
            require(type(entry['component_calls']) is list and 0 < len(entry['component_calls']) <= 32, 'DSL component map call chain differs')
        for call in entry.get('component_calls', []):
            require(set(call) == {'name', 'line', 'column'} and type(call['name']) is str and call['name'], 'DSL component map call differs')
            require(type(call['line']) is int and 0 < call['line'] <= len(raw_lines) and type(call['column']) is int
                    and 0 < call['column'] <= len(raw_lines[call['line'] - 1]) + 1, 'DSL component map call position differs')
        require(index + 3 < len(lines) and lines[index + 1] == f'#line {entry["source_line"]} "{entry["source_file"]}"', 'DSL #line marker differs')
        require(lines[index + 3] == f'#line {index + 5} "{header.name}"', 'DSL generated #line reset differs')
        entries.append(dict(**entry, generated_begin_line=index + 3, generated_end_line=index + 3))
    result = dict(schema_version=1, artifact_kind='dsl-native-source-map', generated_file=header.name,
                  generated_sha256=runner.sha256(header), sources=source_files, entries=entries)
    write_changed(output, result)
    return result


def load_verified(path, header):
    data = json.loads(path.read_text(encoding='utf-8'))
    require(data['schema_version'] == 1 and data['artifact_kind'] == 'dsl-native-source-map', 'DSL source map schema differs')
    require(data['generated_file'] == header.name and data['generated_sha256'] == runner.sha256(header), 'DSL generated header/map hash differs')
    resolved_sources = {}
    for name, source in data['sources'].items():
        source_path = Path(source['path'])
        if (path.parent / name).is_file() and runner.sha256(path.parent / name) == source['sha256']:
            source_path = path.parent / name
        require(source_path.name == name and runner.sha256(source_path) == source['sha256'], 'DSL source/map hash differs')
        resolved_sources[name] = str(source_path.resolve())
    require(type(data['entries']) is list, 'DSL map entries must be a list')
    lines = header.read_text(encoding='utf-8').splitlines()
    for entry in data['entries']:
        require(all(type(entry[key]) is int and entry[key] > 0 for key in ('source_line', 'source_column')), 'DSL map position types differ')
        begin = entry['generated_begin_line']
        require(type(begin) is int and begin >= 3 and entry['generated_end_line'] == begin and begin < len(lines), 'DSL generated span differs')
        marker = json.loads(lines[begin - 3].removeprefix('// gui-map '))
        require(set(entry) == set(marker) | {'generated_begin_line', 'generated_end_line'}, 'DSL map entry fields differ')
        keys = ('source_file', 'source_line', 'source_column', 'context') + (('component_calls',) if 'component_calls' in marker else ())
        require(marker == {key: entry[key] for key in keys}, 'DSL map entry/marker differs')
        require(entry['source_file'] in data['sources'], 'DSL map entry source differs')
    require(len(data['entries']) == sum(line.startswith('// gui-map ') for line in lines), 'DSL source map has missing/duplicate spans')
    require(len({entry['generated_begin_line'] for entry in data['entries']}) == len(data['entries']), 'DSL source map duplicate spans')
    data['resolved_source_paths'] = resolved_sources
    return data


MSVC = re.compile(r'^(?P<file>.+?)\((?P<line>\d+)(?:,(?P<column>\d+))?\)\s*:\s*(?P<severity>(?:fatal )?error|warning)\s+(?P<code>[A-Z]+\d+)\s*:\s*(?P<message>.*)$')
GNU = re.compile(r'^(?P<file>.+?):(?P<line>\d+):(?P<column>\d+):\s*(?P<severity>(?:fatal )?error|warning):\s*(?P<message>.*)$')


def translate(text, data):
    diagnostics = []
    for original in text.splitlines():
        match = MSVC.match(original.strip()) or GNU.match(original.strip())
        if not match:
            continue
        item = match.groupdict()
        filename = item['file'].replace('\\', '/').rsplit('/', 1)[-1]
        line = int(item['line'])
        candidates = []
        for entry in data['entries']:
            if filename == entry['source_file'] and line == entry['source_line']:
                candidates.append(entry)
            elif filename == data['generated_file'] and entry['generated_begin_line'] <= line <= entry['generated_end_line']:
                candidates.append(entry)
        status = 'mapped' if len(candidates) == 1 else 'ambiguous' if candidates else 'unmapped'
        result = dict(status=status, original=original, compiler_file=item['file'], compiler_line=line,
                      compiler_column=int(item['column']) if item.get('column') else None,
                      severity=item['severity'], code=item.get('code'), message=item['message'], source=None,
                      candidates=[dict(file=data.get('resolved_source_paths', {}).get(entry['source_file'], data['sources'][entry['source_file']]['path']), line=entry['source_line'],
                                       column=entry['source_column'], context=entry['context'],
                                       **(dict(component_calls=entry['component_calls']) if 'component_calls' in entry else {})) for entry in candidates])
        if status == 'mapped':
            result['source'] = result['candidates'][0]
        diagnostics.append(result)
    return diagnostics


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seal', action='store_true')
    parser.add_argument('--header', required=True, type=Path)
    parser.add_argument('--map', required=True, type=Path)
    parser.add_argument('--source', action='append', type=Path, default=[])
    parser.add_argument('--diagnostics', type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args(argv)
    try:
        if args.seal:
            require(args.source and not args.diagnostics, '--seal requires sources and no diagnostics')
            seal(args.header, args.source, args.map)
        else:
            require(args.diagnostics and args.output and not args.source, 'translation requires diagnostics and output')
            data = load_verified(args.map, args.header)
            result = dict(schema_version=1, artifact_kind='dsl-translated-native-diagnostics', diagnostics=translate(args.diagnostics.read_text(encoding='utf-8'), data),
                          source_map_sha256=runner.sha256(args.map), diagnostics_sha256=runner.sha256(args.diagnostics))
            with args.output.open('x', encoding='utf-8', newline='\n') as stream:
                json.dump(result, stream, ensure_ascii=False, indent=2); stream.write('\n')
    except (ValueError, KeyError, TypeError, OSError) as error:
        print(f'DSL source mapping failed: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
