"""Generate the fixed common Editor experiment case from validated JSON."""
import argparse
import math
from pathlib import Path
from fixture_codegen import cpp_string, load_fixtures


def generate(fixtures, output):
    d = load_fixtures(fixtures)["editor"]
    if (len(d["console"]) != 2 or len(d["split"]) != 3 or any(type(n) is not int or n <= 0 for n in d["split"])
            or any(type(d["inspector"][axis]) not in (int, float) or not math.isfinite(d["inspector"][axis]) for axis in ("x", "y", "z"))):
        raise ValueError("Invalid Editor geometry, coordinates or console shape")
    if (d["tree"] != [{"name": "Scene", "children": ["Camera", "Light", "Cube"]}]
            or d["inspector"]["selection"] != "Cube" or d["shortcut"] != "Ctrl+S"
            or d["drag_drop"] != {"source": "Cube", "target": "Scene", "expected_parent": "Scene"}
            or d["viewport"]["kind"] != "placeholder" or sum(d["split"]) != d["size"][0]):
        raise ValueError("Version the Editor contract before changing its topology/actions")
    text = "#pragma once\n#include <array>\n#include <string_view>\nnamespace experiment::editor_fixture {\n"
    text += f"inline constexpr int width={d['size'][0]}, height={d['size'][1]}, left={d['split'][0]}, center={d['split'][1]}, right={d['split'][2]};\n"
    text += "inline constexpr std::array<std::string_view,3> nodes={" + ",".join(map(cpp_string, d["tree"][0]["children"])) + "};\n"
    text += "inline constexpr std::array<float,3> xyz={" + ",".join(str(float(d["inspector"][axis])) + "f" for axis in ("x", "y", "z")) + "};\n"
    text += "inline constexpr std::array<std::string_view,2> console={" + ",".join(map(cpp_string, d["console"])) + "};\n"
    text += "inline constexpr auto viewport=" + cpp_string(d["viewport"]["label"] + " (placeholder)") + ";\n}\n"
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text(encoding="utf-8") != text:
        output.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--fixtures", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    a = p.parse_args()
    generate(a.fixtures, a.output)
