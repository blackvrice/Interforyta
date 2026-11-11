"""Generate shared domain inputs for independent candidates; no expected frames or UI engine code."""
import argparse
from pathlib import Path

from authoring_prototypes import load_inputs
from fixture_codegen import cpp_string


def generate(directory=None):
    spec, cases, hashes = load_inputs(directory)
    settings, dashboard, tokens = cases["settings"], cases["dashboard"], cases["tokens"]
    lines = ['// Generated domain inputs only; no oracle frames.\n#pragma once',
             '#include "recording.hpp"', '#include <array>', 'namespace authoring_input {',
             'namespace pc = graphics_ui::prototype_contract;']
    def constant(name, value):
        kind = "std::string_view" if type(value) is str else "bool" if type(value) is bool else "int"
        literal = cpp_string(value) if type(value) is str else str(value).lower()
        lines.append(f'inline constexpr {kind} {name} = {literal};')
    for field, value in settings["initial"].items(): constant(f'initial_{field}', value)
    for field, value in settings["expected"].items(): constant(f'expected_{field}', value)
    for name, value in (('settings_width', settings['size'][0]), ('settings_height', settings['size'][1]),
                        ('dashboard_width', dashboard['size'][0]), ('dashboard_height', dashboard['size'][1]),
                        ('breakpoint', dashboard['responsive_breakpoint']), ('control_height', tokens['control_height']),
                        ('connection_error', dashboard['error'])): constant(name, value)
    for group in ('settings', 'dashboard'):
        for field, value in spec[group].items():
            if type(value) is int: constant(f'{group}_{field}', value)
    lines.append('inline const std::map<std::string, std::string> fixture_sha256 = {')
    lines.extend(f'{{{cpp_string(path)}, {cpp_string(value)}}},' for path, value in hashes.items())
    lines.append('};')
    for theme in ('dark', 'light'):
        lines.append(f'inline const std::map<std::string, std::string> {theme} = {{')
        lines.extend(f'{{{cpp_string(role)}, {cpp_string(value)}}},' for role, value in tokens[theme].items())
        lines.append('};')
    lines.extend(['struct Event { std::string action; pc::Value value; bool accepted; };',
                  'inline std::vector<Event> settings_events() { return {'])
    for event in settings['events']:
        value = event.get('value')
        literal = ('std::string(' + cpp_string(value) + ')' if type(value) is str else
                   str(value).lower() if type(value) is bool else 'std::int64_t(' + str(value) + ')' if type(value) is int else 'std::monostate{}')
        lines.append(f'{{{cpp_string(event["action"])}, {literal}, {str(event.get("expected_accepted", False)).lower()}}},')
    lines.extend(['}; }', 'struct Card { std::string id, title; int value; };', 'inline std::vector<Card> cards() { return {'])
    for identity, card in zip(spec['dashboard']['card_ids'], dashboard['cards'], strict=True):
        lines.append(f'{{{cpp_string(identity)}, {cpp_string(card["title"])}, {card["value"]}}},')
    lines.extend(['}; }', f'inline constexpr std::array<std::string_view, {len(spec["dashboard"]["events"])}> dashboard_events = {{'])
    lines.extend(cpp_string(event) + ',' for event in spec['dashboard']['events'])
    lines.extend(['};', '}'])
    return '\n'.join(lines) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--fixtures', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    content = generate(args.fixtures)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    if not args.output.exists() or args.output.read_text(encoding='utf-8') != content:
        args.output.write_text(content, encoding='utf-8', newline='\n')


if __name__ == '__main__':
    main()
