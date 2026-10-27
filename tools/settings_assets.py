"""Generate experiment style data and RmlUi styles from the common presentation fixture."""
import argparse
import json
from pathlib import Path
from fixture_codegen import cpp_string


def generate(fixtures, output):
    presentation = json.loads((fixtures / "settings-presentation.json").read_text(encoding="utf-8"))
    tokens = json.loads((fixtures / "tokens.json").read_text(encoding="utf-8"))
    if presentation["schema_version"] != 1 or presentation["size"] != [1000, 700]:
        raise ValueError("Unsupported Settings presentation")
    controls = presentation["controls"]
    if list(controls) != ["volume", "notifications", "language", "username", "dark", "save"]:
        raise ValueError("Control contract changed")
    for rect in [presentation["panel"], presentation["title"], *controls.values()]:
        if len(rect) != 4 or not all(type(n) is int and n >= 0 for n in rect) or min(rect[2:]) <= 0:
            raise ValueError("Invalid Settings geometry")
    rect_cpp = lambda r: "Rect{" + ",".join(map(str, r)) + "}"
    header = "#pragma once\n#include <array>\n#include <cstdint>\n#include <string_view>\nnamespace experiment::style {\n"
    header += "struct Rect { float x,y,w,h; };\n"
    header += "struct Palette { std::uint32_t background,surface,text,accent,error; };\n"
    header += f"inline constexpr int revision={presentation['revision']}, width=1000, height=700;\n"
    header += f"inline constexpr int body_px={tokens['font']['body_px']}, heading_px={tokens['font']['heading_px']};\n"
    header += f"inline constexpr auto font_family={cpp_string(presentation['font_family'])};\ninline constexpr auto font_file={cpp_string(presentation['font_file'])};\n"
    for theme in ("dark", "light"):
        values = ["0xff" + tokens[theme][k][1:] + "u" for k in ("background", "surface", "text", "accent", "error")]
        header += f"inline constexpr Palette {theme}_palette={{{','.join(values)}}};\n"
    header += f"inline constexpr auto panel={rect_cpp(presentation['panel'])};\ninline constexpr auto title={rect_cpp(presentation['title'])};\n"
    for name, rect in controls.items():
        header += f"inline constexpr auto {name}={rect_cpp(rect)};\n"
    for name, y in presentation["labels"].items():
        header += f"inline constexpr int {name}_y={y};\n"
    header += "}\n"
    css = ('body { width:100%; height:100%; margin:0; padding:0; font-family:"Malgun Gothic"; '
           f'font-size:{tokens["font"]["body_px"]}px; background-color:{tokens["dark"]["background"]}; color:{tokens["dark"]["text"]}; }}\n')
    css += f'body.light {{ background-color:{tokens["light"]["background"]}; color:{tokens["light"]["text"]}; }}\n'
    for name, rect in {"panel": presentation["panel"], "title": presentation["title"], **controls}.items():
        x, y, w, h = rect
        css += f"#{name} {{ position:absolute; left:{x}px; top:{y}px; width:{w}px; height:{h}px; box-sizing:border-box; margin:0; }}\n"
    css += f'#title {{ font-size:{tokens["font"]["heading_px"]}px; }}\n'
    for name, y in presentation["labels"].items():
        css += f"#{name}-label {{ position:absolute; left:24px; top:{y}px; width:500px; height:24px; margin:0; }}\n"
    for theme, selector in (("dark", "body"), ("light", "body.light")):
        t = tokens[theme]
        css += f'{selector} #panel {{ background-color:{t["surface"]}; }}\n'
        css += f'{selector} input, {selector} select {{ background-color:{t["surface"]}; color:{t["text"]}; border-color:{t["accent"]}; }}\n'
        css += f'{selector} #error-label {{ color:{t["error"]}; }}\n'
        css += f'{selector} input:focus, {selector} select:focus {{ border-color:{t["accent"]}; }}\n'
    css += ('input, select { padding:6px; border-width:1px; tab-index:auto; }\n'
            'label.toggle { display:block; padding-left:32px; padding-top:6px; }\n'
            'input.checkbox { position:absolute; left:0; top:6px; width:20px; height:20px; padding:0; }\n'
            'input.checkbox:checked { background-color:#74b8ff; }\n'
            'input.range { padding:0; }\n'
            'input.range slidertrack { height:4px; margin-top:13px; background-color:#74b8ff; }\n'
            'input.range sliderbar { width:16px; height:30px; background-color:#74b8ff; }\n'
            'select selectbox { background-color:#222938; color:#eef2f9; }\n'
            'option { padding:6px; }\n')
    output.mkdir(parents=True, exist_ok=True)
    for name, content in (("settings_style.hpp", header), ("settings.tokens.rcss", css)):
        path = output / name
        if not path.exists() or path.read_text(encoding="utf-8") != content:
            path.write_text(content, encoding="utf-8")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--fixtures", required=True, type=Path)
    p.add_argument("--output", required=True, type=Path)
    a = p.parse_args()
    generate(a.fixtures, a.output)
