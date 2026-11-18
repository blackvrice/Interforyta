"""Run the isolated Windows probe and validate its machine-readable evidence."""

import argparse
import json
from pathlib import Path
import subprocess


CORE_CASES = [
    "pointer-route-and-clip", "focus-key-and-wrap", "capture-outside-and-cancel",
    "ime-unicode-and-lifetime", "tree-replace-and-window-isolation", "semantic-snapshot",
]
NATIVE_CASES = [
    "isolated-desktop", "user32-focus-and-key", "user32-capture-and-loss", "wndproc-ime-and-utf16",
    "idle-imm32-result", "uia-client-role-name-value", "uia-retained-fragment-unavailable",
]
EXACT_COUNTS = {"ime_start": 2, "ime_update": 3, "ime_result": 1, "ime_end": 2, "ime_rejected": 2}
MINIMUM_COUNTS = {"gained_focus": 2, "lost_focus": 1, "capture_changed": 4, "automation_requests": 1}


def validate(record):
    if (record.get("schema_version"), record.get("core_cases"), record.get("native_cases")) != (
        1, CORE_CASES, NATIVE_CASES,
    ):
        raise ValueError("Missing or unexpected platform input cases")
    if record.get("committed_value") != "\ucd08\uae30:\ud55c\uae00\U0001f642":
        raise ValueError("Unexpected committed UTF-8 text")
    counts = record.get("message_counts", {})
    if set(counts) != EXACT_COUNTS.keys() | MINIMUM_COUNTS.keys():
        raise ValueError("Unexpected Windows message count fields")
    for key, expected in EXACT_COUNTS.items():
        if type(counts[key]) is not int or counts[key] != expected:
            raise ValueError(f"Unexpected {key} message count {counts[key]}")
    for key, minimum in MINIMUM_COUNTS.items():
        if type(counts[key]) is not int or counts[key] < minimum:
            raise ValueError(f"Insufficient {key} message count {counts[key]}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = subprocess.run([str(args.executable.resolve(strict=True))], capture_output=True, timeout=50)
    if result.returncode != 0:
        parser.exit(1, f"Native input probe exit {result.returncode}\n{result.stderr.decode('utf-8', 'replace')}")
    if result.stderr:
        parser.exit(1, f"Unexpected native input diagnostics: {result.stderr.decode('utf-8', 'replace')}\n")
    record = json.loads(result.stdout.decode("utf-8"))
    validate(record)
    if args.output:
        args.output.write_bytes(result.stdout)
    print(f"Verified {len(CORE_CASES)} core and {len(NATIVE_CASES)} Windows platform input cases")


if __name__ == "__main__":
    main()
