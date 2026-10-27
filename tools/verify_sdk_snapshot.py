import argparse
import json
from pathlib import Path
from sdk_snapshot import verify_snapshot


def main():
    root = Path(__file__).resolve().parents[1]
    p = argparse.ArgumentParser(description="Verify actual SDK files against receipt and stable lock")
    p.add_argument("snapshot", type=Path)
    p.add_argument("--compatibility", action="store_true")
    a = p.parse_args()
    try:
        dependency = json.loads((root / "dependencies.lock.json").read_text(encoding="utf-8"))["graphics-sdk"]
        receipt = verify_snapshot(a.snapshot, dependency, compatibility=a.compatibility)
    except (ValueError, OSError) as e:
        p.exit(1, f"SDK verification failed: {e}\n")
    print(json.dumps({"verified": True, "commit": receipt["commit"], "mode": receipt["mode"],
                      "manifest_sha256": receipt["manifest_sha256"], "file_count": len(receipt["files"])}))


if __name__ == "__main__":
    main()
