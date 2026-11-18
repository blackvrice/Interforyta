"""Embed unchanged DSL source bytes; parsing and type checks happen in the C++ candidate."""
import argparse
from pathlib import Path
from fixture_codegen import cpp_string


def generate(directory):
    lines = ['// Raw DSL source only; no AST or oracle generation.', '#pragma once', '#include <string_view>', 'namespace authoring_source {']
    for workload in ('settings', 'dashboard'):
        source = (directory / f'{workload}.gui').read_bytes().decode('utf-8')
        lines.append(f'inline constexpr std::string_view {workload} = {cpp_string(source)};')
    for name in ('dashboard_change', 'dynamic_list', 'nested_state'):
        source = directory / f'{name}.gui'
        if source.exists():
            lines.append(f'inline constexpr std::string_view {name} = {cpp_string(source.read_bytes().decode("utf-8"))};')
    lines.append('}')
    return '\n'.join(lines) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--directory', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    content = generate(args.directory)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    if not args.output.exists() or args.output.read_text(encoding='utf-8') != content:
        args.output.write_text(content, encoding='utf-8', newline='\n')


if __name__ == '__main__':
    main()
