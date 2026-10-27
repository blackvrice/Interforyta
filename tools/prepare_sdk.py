"""Export a committed SDK snapshot without touching its working tree or Git index."""
import argparse
import json
from pathlib import Path
from sdk_snapshot import export_snapshot

def main():
    root = Path(__file__).resolve().parents[1]
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path)
    p.add_argument("--ref", help="Explicit compatibility override; stable uses the lock")
    p.add_argument("--destination", type=Path, default=root / ".deps/sdk-stable")
    a = p.parse_args()
    try:
        dependency = json.loads((root / "dependencies.lock.json").read_text(encoding="utf-8"))["graphics-sdk"]
        receipt = export_snapshot(a.source, a.destination, root, dependency, ref=a.ref)
    except (ValueError, OSError) as e:
        p.exit(1, f"SDK export failed: {e}\n")
    print(json.dumps({k: v for k, v in receipt.items() if k != "files"}, indent=2))


if __name__ == "__main__":
    main()
