"""SDK source export and content verification. No SDK working-tree writes."""
import hashlib
import io
import json
import re
import shutil
import stat
import subprocess
import tempfile
import time
import zipfile
from pathlib import Path, PurePosixPath

RECEIPT = "graphicsui-snapshot.json"
BUILD_PATHS = ("CMakeLists.txt", "include", "src", "cmake", "LICENSE")


def safe_name(name):
    path = PurePosixPath(name)
    if (not name or name in (".", "..") or name != path.as_posix() or path.is_absolute() or
            any(part in (".", "..") for part in path.parts) or any(c in name for c in "\\:|\n\r")):
        raise ValueError(f"Invalid snapshot path: {name!r}")
    return path


def manifest_digest(files):
    if not files:
        raise ValueError("Empty SDK manifest")
    folded = set()
    lines = []
    for name, digest in sorted(files.items()):
        safe_name(name)
        if name.casefold() in folded or not re.fullmatch(r"[0-9a-f]{64}", digest):
            raise ValueError(f"Invalid or duplicate manifest entry: {name}")
        folded.add(name.casefold())
        lines.append(f"{name}|{digest}\n")
    return hashlib.sha256("".join(lines).encode("utf-8")).hexdigest()


def directory_manifest(directory):
    directory = Path(directory)
    if directory.is_symlink():
        raise ValueError("SDK snapshot root cannot be a symlink")
    files = {}
    for path in sorted(directory.rglob("*")):
        if path.is_symlink():
            raise ValueError(f"SDK snapshot cannot contain symlinks: {path}")
        if path.is_file() and path != directory / RECEIPT:
            name = path.relative_to(directory).as_posix()
            safe_name(name)
            files[name] = hashlib.sha256(path.read_bytes()).hexdigest()
    return files


def verify_snapshot(directory, dependency, *, compatibility=False):
    directory = Path(directory)
    receipt = json.loads((directory / RECEIPT).read_text(encoding="utf-8"))
    if receipt.get("schema_version") != 2:
        raise ValueError("SDK snapshot schema 2 required; export to a fresh directory")
    if not re.fullmatch(r"[0-9a-f]{40}", receipt.get("commit", "")):
        raise ValueError("SDK snapshot must identify an exact commit")
    expected_mode = "explicit-compatibility" if compatibility else "stable"
    if receipt.get("mode") != expected_mode:
        raise ValueError(f"Expected SDK snapshot mode {expected_mode}")
    recorded = receipt.get("files", {})
    digest = manifest_digest(recorded)
    if digest != receipt.get("manifest_sha256"):
        raise ValueError("SDK receipt manifest digest mismatch")
    if not compatibility:
        if receipt["commit"] != dependency["commit"]:
            raise ValueError("SDK snapshot commit differs from stable lock")
        if digest != dependency.get("snapshot_manifest_sha256"):
            raise ValueError("SDK source content differs from stable lock")
    actual = directory_manifest(directory)
    if actual != recorded:
        missing = sorted(recorded.keys() - actual.keys())
        extra = sorted(actual.keys() - recorded.keys())
        changed = sorted(k for k in actual.keys() & recorded.keys() if actual[k] != recorded[k])
        raise ValueError(f"SDK content mismatch: missing={missing}, extra={extra}, changed={changed}")
    return receipt


def git_output(source, *args):
    return subprocess.check_output(["git", "-C", str(source), *args])


def publish_snapshot(staging, destination):
    """Allow short Windows directory-handle contention without replacing another export."""
    delays = (0.05, 0.1, 0.2, 0.4)
    for attempt in range(len(delays) + 1):
        if destination.exists():
            raise ValueError("Destination appeared during export; use a fresh directory")
        try:
            # Windows rename refuses an existing destination, including an empty directory.
            staging.rename(destination)
            return
        except PermissionError as error:
            if getattr(error, "winerror", None) not in (5, 32, 33) or attempt == len(delays):
                raise
            time.sleep(delays[attempt])


def export_snapshot(source, destination, workspace, dependency, *, ref=None):
    workspace = Path(workspace).resolve()
    destination = Path(destination).resolve()
    if not any(destination.is_relative_to(workspace / base) and destination != workspace / base
               for base in (".deps", "out")):
        raise ValueError("SDK export destination must be below GraphicsUI/.deps or GraphicsUI/out")
    source = Path(source).resolve()
    if destination.is_relative_to(source) or source.is_relative_to(destination):
        raise ValueError("SDK source and export destination must not overlap")
    if destination.exists() and (not destination.is_dir() or any(destination.iterdir())):
        raise ValueError("Destination must be empty; use a fresh snapshot directory")
    selected = ref if ref is not None else dependency["commit"]
    commit = git_output(source, "rev-parse", f"{selected}^{{commit}}").decode("ascii").strip()
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise ValueError("SDK ref did not resolve to an exact commit")
    if ref is None and commit != dependency["commit"]:
        raise ValueError("Stable SDK commit mismatch")
    # The stable manifest pins the CRLF Git archive bytes verified on Windows.
    archive_config = ("-c", "core.autocrlf=true", "-c", "core.eol=crlf") if ref is None else ()
    archive = git_output(source, *archive_config, "archive", "--format=zip", commit, *BUILD_PATHS)
    destination.parent.mkdir(parents=True, exist_ok=True)
    staging = Path(tempfile.mkdtemp(prefix=".sdk-export-", dir=destination.parent)).resolve()
    try:
        with zipfile.ZipFile(io.BytesIO(archive)) as z:
            seen = set()
            for entry in z.infolist():
                name = entry.filename.rstrip("/") if entry.is_dir() else entry.filename
                safe_name(name)
                if name.casefold() in seen or stat.S_ISLNK(entry.external_attr >> 16):
                    raise ValueError(f"Invalid duplicate/symlink archive entry: {name}")
                seen.add(name.casefold())
            z.extractall(staging)
        files = directory_manifest(staging)
        receipt = {"schema_version": 2, "commit": commit,
                   "archive_sha256": hashlib.sha256(archive).hexdigest(),
                   "manifest_sha256": manifest_digest(files), "files": files,
                   "source": str(Path(source).resolve()), "paths": list(BUILD_PATHS),
                   "mode": "explicit-compatibility" if ref is not None else "stable"}
        (staging / RECEIPT).write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
        verify_snapshot(staging, dependency, compatibility=ref is not None)
        if destination.exists():
            destination.rmdir()
        publish_snapshot(staging, destination)
        return receipt
    finally:
        if staging.exists():
            if not staging.is_relative_to(workspace):
                raise ValueError("Refusing cleanup outside GraphicsUI")
            shutil.rmtree(staging)
