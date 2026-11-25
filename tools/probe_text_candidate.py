"""Measure isolated HarfBuzz shaping and FreeType grayscale coverage on Windows test fonts."""

import argparse
from hashlib import sha256
import json
from pathlib import Path
import subprocess


def run(*command):
    return subprocess.check_output([str(arg) for arg in command], timeout=30)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native-jsonl", type=Path, required=True)
    parser.add_argument("--hb-shape", type=Path, required=True)
    parser.add_argument("--harfbuzz-archive", type=Path, required=True)
    parser.add_argument("--freetype-probe", type=Path, required=True)
    parser.add_argument("--fonts", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True)
    hb = args.hb_shape.resolve()
    ft = args.freetype_probe.resolve()
    archive_sha = sha256(args.harfbuzz_archive.read_bytes()).hexdigest()
    require(archive_sha == "74cb07d47138f99ac62527e272c952f95c1efe75af602f79f9a21b48d6b73fb1",
            "Unexpected HarfBuzz release archive")
    require(b"12.3.2" in run(hb, "--version"), "Expected HarfBuzz 12.3.2")
    font_paths = {name: args.fonts / filename for name, filename in (
        ("Segoe UI", "segoeui.ttf"), ("Malgun Gothic", "malgun.ttf"), ("Segoe UI Emoji", "seguiemj.ttf"))}
    native = {row["case"]: row for row in map(json.loads, args.native_jsonl.read_bytes().splitlines())}
    observations = {}

    def shape(case, family):
        row = native[case]
        text = args.output / (case + ".utf8")
        if not text.exists():
            text.write_bytes(row["text"].encode("utf-8") + b"\n")
        glyphs = json.loads(run(hb, "--font-funcs=ot", "--utf8-clusters", "--no-glyph-names", "--output-format=json",
                                f"--text-file={text.resolve()}", font_paths[family].resolve()))
        require(glyphs and all(type(g["g"]) is int and g["cl"] in row["scalar_bytes"][:-1] for g in glyphs),
                f"{case}: HarfBuzz cluster value was outside UTF-8 scalar boundaries")
        key = f"{case} / {family}"
        observations[key] = {"missing": sum(g["g"] == 0 for g in glyphs),
                             "native_utf16_cluster_lengths": row["native_utf16_cluster_lengths"],
                             "glyphs": glyphs}
        return observations[key]

    for case in ("latin", "combining", "arabic"):
        record = shape(case, "Segoe UI")
        require(record["missing"] == 0, f"{case}: selected shaping face lacks a glyph")
        pixels = json.loads(run(ft, font_paths["Segoe UI"].resolve(), *(g["g"] for g in record["glyphs"])))
        require(pixels["freetype"] == "2.13.3" and pixels["nonzero_gray_samples"] > 0, f"{case}: no FreeType coverage")
        record["raster"] = pixels

    for case, fallback in (("hangul", "Malgun Gothic"), ("emoji-zwj", "Segoe UI Emoji")):
        base = shape(case, "Segoe UI")
        chosen = shape(case, fallback)
        require(base["missing"] > 0 and chosen["missing"] == 0,
                f"{case}: explicit system font substitution did not resolve missing glyphs")
        require(fallback in [run["family"] for run in native[case]["runs"]],
                f"{case}: native DirectWrite selected a different system font")
    result = {"harfbuzz": "12.3.2", "harfbuzz_win64_sha256": archive_sha,
              "font_sha256": {name: sha256(path.read_bytes()).hexdigest() for name, path in font_paths.items()},
              "shaping_runs": observations,
              "scope": "HarfBuzz OpenType shaping and separate FreeType grayscale probe; explicit system font selection"}
    (args.output / "candidate.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps({"runs": len(observations), "rasterized_cases": len([r for r in observations.values() if "raster" in r])}))


if __name__ == "__main__":
    main()
