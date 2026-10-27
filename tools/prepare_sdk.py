"""Export a committed SDK snapshot without touching its working tree or Git index."""
import argparse
import hashlib
import io
import json
import subprocess
import zipfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser()
p.add_argument("source", type=Path)
p.add_argument("--ref", help="Explicit compatibility override; stable uses the lock")
p.add_argument("--destination", type=Path, default=root / ".deps/graphics-sdk")
a = p.parse_args()
pin = a.ref or json.loads((root / "dependencies.lock.json").read_text())["graphics-sdk"]["commit"]
commit = subprocess.check_output(["git", "-C", str(a.source), "rev-parse", f"{pin}^{{commit}}"], text=True).strip()
if not a.ref and commit != pin:
    raise SystemExit("Stable SDK pin mismatch")
destination = a.destination.resolve()
if not destination.is_relative_to(root) or destination == root:
    raise SystemExit("Destination must be a dedicated directory inside GraphicsUI")
if destination.exists() and any(destination.iterdir()):
    raise SystemExit("Destination must be empty; use a fresh snapshot directory")
archive = subprocess.check_output(["git", "-C", str(a.source), "archive", "--format=zip", commit,
                                   "CMakeLists.txt", "include", "src", "cmake", "LICENSE"])
destination.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(io.BytesIO(archive)) as z:
    for entry in z.infolist():
        if not (destination / entry.filename).resolve().is_relative_to(destination):
            raise SystemExit("Invalid archive path")
    z.extractall(destination)
receipt = {"commit": commit, "archive_sha256": hashlib.sha256(archive).hexdigest(), "source": str(a.source.resolve()), "paths": ["CMakeLists.txt", "include", "src", "cmake", "LICENSE"], "mode": "explicit-compatibility" if a.ref else "stable"}
(destination / "graphicsui-snapshot.json").write_text(json.dumps(receipt, indent=2) + "\n")
print(json.dumps(receipt))
