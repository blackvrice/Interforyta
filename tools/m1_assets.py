"""Generate immutable M1 variant constants without changing the baseline fixtures."""
import argparse
import json
from pathlib import Path


def generate(fixtures, output):
    d = json.loads((fixtures / "m1-dashboard.json").read_text(encoding="utf-8"))
    tokens = json.loads((fixtures / "tokens.json").read_text(encoding="utf-8"))["change_task"]
    if (d["schema_version"] != 1 or d["case_id"] != "m1-dashboard-v1"
            or any(d[k] != tokens[k] for k in ("accent", "medium_spacing", "body_px"))
            or d["latency"] != {"title": "Latency", "unit": "ms", "initial": 24, "updated": 42}
            or d["card_columns"] != {"wide": 4, "narrow": 2} or d["ranking_allowed"] is not False):
        raise ValueError("M1 protocol changed; version and re-register the trial")
    text = ("#pragma once\n#include <cstdint>\nnamespace experiment::m1_fixture {\n"
            f"inline constexpr std::uint32_t accent=0xff{d['accent'][1:]}u;\n"
            f"inline constexpr int font_px={d['body_px']}, medium={d['medium_spacing']}, initial_latency=24, updated_latency=42;\n"
            "}\n")
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text(encoding="utf-8") != text:
        output.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--fixtures", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    a = p.parse_args()
    generate(a.fixtures, a.output)
