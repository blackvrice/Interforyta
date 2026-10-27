"""Validate common task fixtures and generate the C++ Settings acceptance case."""
import argparse
import json
import re
from pathlib import Path

SETTERS = {"set_volume": int, "set_notifications": bool, "set_language": str,
           "set_username": str, "set_dark": bool}
MODEL_TYPES = {"volume": int, "notifications": bool, "language": str,
               "username": str, "dark": bool, "save_count": int}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def load_fixtures(directory):
    cases = {name: json.loads((Path(directory) / f"{name}.json").read_text(encoding="utf-8"))
             for name in ("settings", "dashboard", "editor", "tokens")}
    for name, case in cases.items():
        require(case.get("schema_version") == 1, f"{name}: unsupported schema_version")
        if name != "tokens":
            require(case.get("screen") == name, f"{name}: screen mismatch")
            require(len(case.get("size", [])) == 2 and all(type(n) is int and n > 0 for n in case["size"]),
                    f"{name}: invalid screen size")
    settings = cases["settings"]
    for key in ("initial", "expected"):
        model = settings[key]
        require(set(model) == set(MODEL_TYPES), f"settings: {key} model fields differ")
        for field, field_type in MODEL_TYPES.items():
            require(type(model[field]) is field_type, f"settings: invalid {key}.{field}")
        require(model["language"] in settings["languages"], f"settings: invalid {key}.language")
    require(settings["validation"] == {"username_min_codepoints": 1, "username_max_codepoints": 32,
                                       "volume_min": 0, "volume_max": 100},
            "settings: changed validation needs a versioned domain contract")
    require(bool(settings["events"]), "settings: no acceptance events")
    for event in settings["events"]:
        action = event.get("action")
        if action == "save":
            require(type(event.get("expected_accepted")) is bool, "save: expected_accepted must be bool")
        else:
            require(action in SETTERS and type(event.get("value")) is SETTERS[action],
                    f"settings: invalid event {action}")
            if action == "set_language":
                require(event["value"] in settings["languages"], "settings: unknown language")
    listing = cases["dashboard"]["list"]
    for key in ("count", "row_height", "viewport_height"):
        require(type(listing[key]) is int and listing[key] > 0, f"dashboard: invalid {key}")
    require(type(listing["overscan"]) is int and listing["overscan"] >= 0, "dashboard: invalid overscan")
    require(0 <= listing["selection"] < listing["count"], "dashboard: selection outside model")
    require(set(cases["dashboard"]["states"]) == {"loading", "ready", "error"}, "dashboard: missing state")
    require(cases["editor"]["docking_required"] is False, "editor: common baseline must stay split")
    for theme in ("dark", "light"):
        require(set(cases["tokens"][theme]) == {"background", "surface", "text", "accent", "error"}, "tokens: missing theme role")
        require(all(re.fullmatch(r"#[0-9a-fA-F]{6}", value) for value in cases["tokens"][theme].values()), "tokens: invalid color")
    return cases


def cpp_string(value):
    return '"' + "".join(f"\\{byte:03o}" for byte in value.encode("utf-8")) + '"'


def model_expression(model):
    return "SettingsModel{" + ", ".join(cpp_string(model[k]) if t is str else
        str(model[k]).lower() for k, t in MODEL_TYPES.items()) + "}"


def generate(cases):
    settings = cases["settings"]
    events = []
    for event in settings["events"]:
        value = event.get("value")
        events.append("    Event{Action::%s, %s, %s, %s, %s}" % (
            event["action"], cpp_string(value) if type(value) is str else '""',
            value if type(value) is int else 0,
            str(value).lower() if type(value) is bool else "false",
            str(event.get("expected_accepted", False)).lower()))
    return ("// Generated from fixtures/settings.json; do not edit.\n#pragma once\n"
            "#include <array>\n#include <graphics-ui/research/fixtures.hpp>\n"
            "namespace graphics_ui::research::fixture_case {\n"
            "enum class Action { set_volume, set_notifications, set_language, set_username, set_dark, save };\n"
            "struct Event { Action action; std::string_view text; int number; bool boolean; bool accepted; };\n"
            f"inline SettingsModel initial() {{ return {model_expression(settings['initial'])}; }}\n"
            f"inline SettingsModel expected() {{ return {model_expression(settings['expected'])}; }}\n"
            f"inline constexpr std::array<Event, {len(events)}> events = {{{{\n" + ",\n".join(events) + "\n}};\n}\n")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--fixtures", type=Path, default=Path(__file__).resolve().parents[1] / "fixtures")
    p.add_argument("--output", type=Path)
    a = p.parse_args()
    try:
        content = generate(load_fixtures(a.fixtures))
    except (ValueError, KeyError, OSError) as e:
        p.exit(1, f"Fixture validation failed: {e}\n")
    if a.output:
        a.output.parent.mkdir(parents=True, exist_ok=True)
        if not a.output.exists() or a.output.read_text(encoding="utf-8") != content:
            a.output.write_text(content, encoding="utf-8")
    print("Four fixture schemas validated; Settings acceptance case generated from JSON")


if __name__ == "__main__":
    main()
