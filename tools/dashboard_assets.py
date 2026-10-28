"""Generate Dashboard experiment data from the validated common JSON fixture."""
import argparse
from pathlib import Path
from fixture_codegen import cpp_string, load_fixtures


def generate(directory, output):
    d = load_fixtures(directory)["dashboard"]
    if d["list"]["label_format"] != "Item {index}" or len(d["cards"]) != 3 or len(d["chart"]) != 8:
        raise ValueError("Version the Dashboard presentation before changing its shape")
    listing = d["list"]
    header = "#pragma once\n#include <array>\n#include <string_view>\nnamespace experiment::dashboard_fixture {\n"
    for name, value in {"width": d["size"][0], "height": d["size"][1], "sidebar_width": d["sidebar_width"],
                        "breakpoint": d["responsive_breakpoint"], **{k: listing[k] for k in ("count", "row_height", "viewport_height", "overscan", "selection")}}.items():
        header += f"inline constexpr int {name}={value};\n"
    labels = [cpp_string(f"{c['title']}: {c['value']}") for c in d["cards"]]
    header += "inline constexpr std::array<std::string_view,3> cards={" + ",".join(labels) + "};\n"
    header += "inline constexpr std::array<int,8> chart={" + ",".join(map(str, d["chart"])) + "};\n"
    header += f"inline constexpr auto error={cpp_string(d['error'])};\n}}\n"
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text(encoding="utf-8") != header:
        output.write_text(header, encoding="utf-8")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--fixtures", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    a = p.parse_args()
    generate(a.fixtures, a.output)
