"""Generate the Grapheme_Cluster_Break, InCB and Extended_Pictographic lookup."""

import argparse
from hashlib import sha256
import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PIN = ROOT / "third_party/unicode/17.0.0"
DEFAULT = ("other", "none", "false")
GCB = set("CR LF Control Extend ZWJ Regional_Indicator Prepend SpacingMark L V T LV LVT".split())
INCB = {"Consonant", "Extend", "Linker"}


def fields(data):
    for line in data.splitlines():
        fields = [field.strip() for field in line.partition("#")[0].split(";")]
        if fields[0]:
            yield fields


def interval(code, value):
    first, delimiter, last = code.partition("..")
    first, last = int(first, 16), int(last if delimiter else first, 16)
    if not 0 <= first <= last <= 0x10FFFF:
        raise ValueError(f"Invalid Unicode interval: {code}")
    return first, last, value


def sorted_disjoint(ranges):
    result = sorted(ranges)
    if not result or any(left[1] >= right[0] for left, right in zip(result, result[1:])):
        raise ValueError("Empty or overlapping property intervals")
    return result


def merged(gcb, indic, pictographic):
    groups = [sorted_disjoint(ranges) for ranges in (gcb, indic, pictographic)]
    cuts = sorted({cut for ranges in groups for start, end, _ in ranges for cut in (start, end + 1)})
    positions = [0] * len(groups)
    result = []
    for first, past in zip(cuts, cuts[1:]):
        values = list(DEFAULT)
        for index, ranges in enumerate(groups):
            while positions[index] < len(ranges) and ranges[positions[index]][1] < first:
                positions[index] += 1
            if positions[index] < len(ranges):
                start, _, value = ranges[positions[index]]
                if start <= first:
                    values[index] = value
        if tuple(values) == DEFAULT:
            continue
        if result and result[-1][1] + 1 == first and result[-1][2] == values:
            result[-1] = (result[-1][0], past - 1, values)
        else:
            result.append((first, past - 1, values))
    return result


def generate(directory):
    manifest = json.loads((PIN / "SOURCES.json").read_bytes())
    files = {}
    for name, record in manifest["files"].items():
        location = PIN if name in {"GraphemeBreakTest.txt", "license.txt"} else directory
        data = (location / name).read_bytes()
        if sha256(data).hexdigest() != record["sha256"]:
            raise ValueError(f"Unexpected SHA-256 for {name}")
        files[name] = data.decode("utf-8")
    gcb = []
    for code, value in fields(files["GraphemeBreakProperty.txt"]):
        if value not in GCB:
            raise ValueError(f"Unknown Grapheme_Cluster_Break value: {value}")
        first, last, name = interval(code, value.lower())
        if value in {"LV", "LVT"}:
            if not 0xAC00 <= first <= last <= 0xD7A3:
                raise ValueError("Found an algorithmic Hangul property outside Hangul syllables")
            continue
        gcb.append((first, last, name))
    indic = []
    for code, prop, *extra in fields(files["DerivedCoreProperties.txt"]):
        if prop != "InCB":
            continue
        (value,) = extra
        if value not in INCB:
            raise ValueError(f"Unknown Indic_Conjunct_Break value: {value}")
        indic.append(interval(code, value.lower()))
    pictographic = [interval(code, "true") for code, prop in fields(files["emoji-data.txt"]) if prop == "Extended_Pictographic"]
    header = [
        f"// Generated from Unicode {manifest['unicode_version']} data. See third_party/unicode/17.0.0/SOURCES.json.",
        "// Derived from Unicode Character Database property data under Unicode License v3.",
        "// Regenerate with tools/generate_unicode_graphemes.py."
    ]
    rows = [f"    {{0x{first:04x}, 0x{last:04x}, {{Gcb::{gcb}, Incb::{incb}, {ep}}}}},"
            for first, last, (gcb, incb, ep) in merged(gcb, indic, pictographic)]
    return ("\n".join(header + rows) + "\n").encode("ascii")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inputs", type=Path)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--output", type=Path, default=ROOT / "src/core/unicode_graphemes.inc")
    args = parser.parse_args()
    try:
        result = generate(args.inputs)
        if args.check:
            if args.output.read_bytes() != result:
                raise ValueError("Generated Unicode table differs from the committed table")
        else:
            args.output.write_bytes(result)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    print(f"Verified generated table: {len(result.splitlines()) - 3} ranges")


if __name__ == "__main__":
    main()
