"""Run all four M1 variants against one final source tree, preserving each run."""
import argparse
import datetime
import json
from pathlib import Path
import uuid

import verify_m1
from verify_settings import FRAMEWORKS


def main(argv=None):
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--configuration", default="Release")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--qt-prefix", type=Path)
    parser.add_argument("--unique-run", action="store_true")
    args = parser.parse_args(argv)
    output = args.output.resolve()
    if args.unique_run:
        output /= datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ-") + uuid.uuid4().hex[:8]
    output.mkdir(parents=True, exist_ok=False)
    results = []
    for framework, short in FRAMEWORKS.items():
        binary = (root / args.build / "benchmarks/competitors" / framework / args.configuration / f"gui_competitor_{short}.exe").resolve()
        child = output / short
        command = ["--framework", framework, "--binary", str(binary), "--output", str(child),
                   "--configuration", args.configuration]
        if args.qt_prefix:
            command += ["--qt-prefix", str(args.qt_prefix)]
        result = {"framework": framework, "status": "failed", "evidence": str(child / "evidence.json")}
        try:
            if verify_m1.main(command):
                raise ValueError("M1 framework acceptance failed")
            data = verify_m1.validate_evidence(child / "evidence.json")
            result.update(status="passed", checks=len(verify_m1.CHECKS), captures=len(data["images"]))
        except (OSError, ValueError, KeyError) as error:
            result["failure"] = str(error)
        results.append(result)
    status = "passed" if all(result["status"] == "passed" for result in results) else "failed"
    summary = {"schema_version": 1, "status": status, "results": results,
               "scope": "Final-source M1 regression; separate from prospective trial timing; no ranking"}
    with (output / "summary.json").open("x", encoding="utf-8") as stream:
        json.dump(summary, stream, ensure_ascii=False, indent=2)
        stream.write("\n")
    print(json.dumps({"status": status, "summary": str(output / "summary.json")}))
    return 0 if status == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
