"""Run the four framework input contracts and retain receipts, images and pixel evidence."""
import argparse
import datetime
import json
import os
from pathlib import Path
import struct
import sys
import uuid
import zlib

import run_experiment as runner

FRAMEWORKS = {"qt-quick": "qt", "slint": "slint", "dear-imgui": "imgui", "rmlui": "rmlui"}
CHECKS = {"S.initial", "S.model-to-view", "S.slider-input", "S.toggle-input", "S.combo-input",
          "S.text-delete", "S.validation-empty", "S.validation-limit", "S.unicode-input-focus",
          "S.tab-to-toggle", "S.theme-keyboard", "S.tab-to-save", "S.final-keyboard-save",
          *("S.geometry." + name for name in ("volume", "notifications", "language", "username", "dark", "save"))}


def read_rgb(path):
    """Decode only the lossless RGB/RGBA8 screenshots emitted by these hosts."""
    data = path.read_bytes()
    if data.startswith(b"P6\n"):
        magic, size, maximum, pixels = data.split(b"\n", 3)
        width, height = map(int, size.split())
        if maximum != b"255" or len(pixels) != width * height * 3:
            raise ValueError("Invalid RGB8 PPM")
        return width, height, pixels
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError("Unsupported screenshot format")
    pos, packed, header = 8, bytearray(), None
    while pos < len(data):
        size = struct.unpack_from(">I", data, pos)[0]
        tag, payload = data[pos + 4:pos + 8], data[pos + 8:pos + 8 + size]
        crc = struct.unpack_from(">I", data, pos + 8 + size)[0]
        if zlib.crc32(tag + payload) & 0xffffffff != crc:
            raise ValueError("PNG CRC mismatch")
        if tag == b"IHDR":
            header = struct.unpack(">IIBBBBB", payload)
        elif tag == b"IDAT":
            packed.extend(payload)
        pos += size + 12
        if tag == b"IEND":
            break
    if not header:
        raise ValueError("Missing PNG header")
    width, height, depth, color, compression, filtering, interlace = header
    if depth != 8 or color not in (2, 6) or (compression, filtering, interlace) != (0, 0, 0):
        raise ValueError("Expected non-interlaced RGB/RGBA8 PNG")
    channels = 3 if color == 2 else 4
    stride = width * channels
    raw = zlib.decompress(packed)
    if len(raw) != (stride + 1) * height:
        raise ValueError("Invalid PNG scanline length")
    previous, rgb = bytearray(stride), bytearray()
    for y in range(height):
        offset = y * (stride + 1)
        kind, row = raw[offset], bytearray(raw[offset + 1:offset + 1 + stride])
        if kind > 4:
            raise ValueError("Invalid PNG filter")
        for i in range(stride):
            left = row[i - channels] if i >= channels else 0
            up, corner = previous[i], previous[i - channels] if i >= channels else 0
            p = left + up - corner
            distances = [abs(p - left), abs(p - up), abs(p - corner)]
            paeth = (left, up, corner)[distances.index(min(distances))]
            predictor = (0, left, up, (left + up) // 2, paeth)[kind]
            row[i] = (row[i] + predictor) & 255
        for i in range(0, stride, channels):
            if channels == 4 and row[i + 3] != 255:
                raise ValueError("Screenshot must be opaque")
            rgb.extend(row[i:i + 3])
        previous = row
    return width, height, bytes(rgb)


def write_png(path, width, height, rgb):
    def chunk(tag, payload):
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", zlib.crc32(tag + payload) & 0xffffffff)
    raw = b"".join(b"\0" + rgb[y * width * 3:(y + 1) * width * 3] for y in range(height))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def validate_checks(data, framework):
    checks = data.get("checks", [])
    if (data.get("schema_version") != 1 or data.get("framework") != framework
            or data.get("complete") is not True or data.get("stage") != 24
            or len(checks) != len(CHECKS) or {c.get("id") for c in checks} != CHECKS
            or any(c.get("passed") is not True for c in checks)):
        raise ValueError("Missing, failed, duplicate or incomplete Settings checks")


def inspect_images(prefix, presentation, tokens):
    evidence = []
    for theme in ("dark", "light"):
        png = Path(str(prefix) + f"-{theme}.png")
        source = png if png.exists() else png.with_suffix(".ppm")
        width, height, rgb = read_rgb(source)
        if [width, height] != presentation["size"]:
            raise ValueError(f"Unexpected screenshot size: {width}x{height}")
        probes = {}
        for name, (x, y) in presentation["pixel_probes"].items():
            observed = "#" + rgb[(y * width + x) * 3:(y * width + x) * 3 + 3].hex()
            expected = tokens[theme][name].lower()
            probes[name] = {"xy": [x, y], "observed": observed, "expected": expected}
            if observed != expected:
                raise ValueError(f"{theme} {name}: {observed} != {expected}")
        if source.suffix == ".ppm":
            write_png(png, width, height, rgb)
        evidence.append({"theme": theme, "size": [width, height], "probes": probes,
                         "png": png.name, "sha256": runner.sha256(png),
                         "raw_sha256": runner.sha256(source)})
    return evidence


def main(argv=None):
    root = Path(__file__).resolve().parents[1]
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--build", required=True, type=Path)
    p.add_argument("--output", required=True, type=Path, help="New directory; existing runs are never overwritten")
    p.add_argument("--configuration", default="Release")
    p.add_argument("--compiler")
    p.add_argument("--environment", type=Path)
    p.add_argument("--qt-prefix", type=Path)
    p.add_argument("--unique-run", action="store_true", help="Append a unique child directory for repeatable CTest runs")
    a = p.parse_args(argv)
    output = (root / a.output).resolve()
    if a.unique_run:
        output /= datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ-") + uuid.uuid4().hex[:8]
    output.mkdir(parents=True, exist_ok=False)
    if a.qt_prefix:
        qt = a.qt_prefix.resolve()
        os.environ["PATH"] = str(qt / "bin") + os.pathsep + os.environ.get("PATH", "")
        os.environ["QT_PLUGIN_PATH"] = str(qt / "plugins")
        os.environ["QML2_IMPORT_PATH"] = str(qt / "qml")
    presentation = json.loads((root / "fixtures/settings-presentation.json").read_text(encoding="utf-8"))
    tokens = json.loads((root / "fixtures/tokens.json").read_text(encoding="utf-8"))
    results = []
    for framework, short in FRAMEWORKS.items():
        prefix = output / short
        binary = (root / a.build / "benchmarks/competitors" / framework / a.configuration / f"gui_competitor_{short}.exe").resolve()
        args = ["--id", f"{output.name}-{short}", "--framework", framework, "--workload", "settings-framework-input-v1",
                "--timeout", "30", "--configuration", a.configuration, "--output", str(prefix) + "-run.json"]
        for key in ("compiler", "environment"):
            if getattr(a, key):
                args += ["--" + key, str(getattr(a, key))]
        code = runner.main(args + ["--", str(binary), "--verify-settings", str(prefix)])
        entry = {"framework": framework, "status": "failed", "receipt": prefix.name + "-run.json"}
        try:
            if code:
                raise ValueError("Framework process receipt did not pass")
            checks_path = Path(str(prefix) + "-checks.json")
            checks = json.loads(checks_path.read_text(encoding="utf-8"))
            validate_checks(checks, framework)
            if checks["presentation_revision"] != presentation["revision"]:
                raise ValueError("Presentation revision mismatch")
            entry.update(status="passed", checks=len(checks["checks"]), checks_sha256=runner.sha256(checks_path),
                         images=inspect_images(prefix, presentation, tokens))
        except (OSError, ValueError, KeyError) as e:
            entry["failure"] = str(e)
        results.append(entry)
    summary = {"schema_version": 1, "created_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
               "status": "passed" if all(r["status"] == "passed" for r in results) else "failed",
               "scope": "Framework input APIs, binding, validation, focus and common logical presentation; native skins differ; OS/IME/accessibility untested",
               "presentation_sha256": runner.sha256(root / "fixtures/settings-presentation.json"), "results": results}
    (output / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": summary["status"], "summary": str(output / "summary.json")}))
    return 0 if summary["status"] == "passed" else 1


if __name__ == "__main__":
    sys.exit(main())
