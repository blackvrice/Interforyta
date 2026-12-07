#!/usr/bin/env python3
"""P29-05: 공식 테마 리소스 트리(themes/common + themes/official/*) 구조·상속·manifest 검증 도구."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
THEMES_DIR = ROOT / "themes"
COMMON_DIR = THEMES_DIR / "common"
OFFICIAL_DIR = THEMES_DIR / "official"
REGISTRY_PATH = ROOT / "docs" / "THEME_ID_REGISTRY.json"

REQUIRED_COMMON_FILES = [
    "manifest.json",
    "tokens.gcss",
    "controls.gcss",
    "templates.gxml",
    "materials/defaults.gcss",
    "animations/defaults.gcss",
    "LICENSE",
]

REQUIRED_MANIFEST_KEYS = [
    "id",
    "version",
    "min_graphics_ui_version",
    "license",
    "display_name",
    "design_language",
    "variant",
]


def _validate_manifest(manifest_path: Path, theme_dir: Path, errors: list[str]) -> dict | None:
    try:
        data = json.loads(manifest_path.read_text(encoding="utf-8"))
    except Exception as exc:
        errors.append(f"{manifest_path}: invalid JSON ({exc})")
        return None

    for key in REQUIRED_MANIFEST_KEYS:
        val = data.get(key)
        if not isinstance(val, str) or not val.strip():
            errors.append(f"{manifest_path}: missing or empty required field '{key}'")

    if data.get("variant") not in {"dark", "light", "high_contrast_dark", "high_contrast_light"}:
        errors.append(f"{manifest_path}: invalid variant '{data.get('variant')}'")

    for rf in data.get("resource_files", []):
        if not isinstance(rf, str) or ".." in Path(rf).parts or Path(rf).is_absolute():
            errors.append(f"{manifest_path}: unsafe resource_files path '{rf}'")
            continue
        if not (theme_dir / rf).exists():
            errors.append(f"{manifest_path}: listed resource file missing '{rf}'")

    return data


def validate_themes_tree() -> tuple[list[str], dict]:
    errors: list[str] = []
    stats = {"common_files": 0, "official_themes": 0}

    # 1) themes/common 필수 파일 및 manifest 검증.
    if not COMMON_DIR.is_dir():
        errors.append("Missing themes/common directory")
        return errors, stats

    for rel in REQUIRED_COMMON_FILES:
        p = COMMON_DIR / rel
        if not p.is_file():
            errors.append(f"Missing required common theme file: themes/common/{rel}")
        else:
            stats["common_files"] += 1

    common_manifest = _validate_manifest(COMMON_DIR / "manifest.json", COMMON_DIR, errors)
    if common_manifest and common_manifest.get("id") != "graphics.common":
        errors.append(f"themes/common/manifest.json id must be 'graphics.common', got '{common_manifest.get('id')}'")

    # 2) themes/official/* 테마 패키지 검증(존재하는 모든 디렉터리 대상).
    registry = json.loads(REGISTRY_PATH.read_text(encoding="utf-8"))
    valid_ids = {t["id"] for t in registry["static_themes"]} | {t["id"] for t in registry["dynamic_themes"]}
    valid_ids |= {v["id"] for v in registry.get("planned_variant_overlays", [])}

    if OFFICIAL_DIR.is_dir():
        for child in sorted(OFFICIAL_DIR.iterdir()):
            if not child.is_dir():
                continue
            mpath = child / "manifest.json"
            tpath = child / "tokens.gcss"
            lpath = child / "LICENSE"
            if not mpath.is_file():
                errors.append(f"{child}: missing manifest.json")
                continue
            if not tpath.is_file():
                errors.append(f"{child}: missing tokens.gcss")
            if not lpath.is_file():
                errors.append(f"{child}: missing LICENSE")
            mdata = _validate_manifest(mpath, child, errors)
            if mdata:
                tid = mdata.get("id", "")
                if tid != child.name:
                    errors.append(f"{mpath}: manifest id '{tid}' must match directory name '{child.name}'")
                if tid not in valid_ids:
                    errors.append(f"{mpath}: theme id '{tid}' is not in docs/THEME_ID_REGISTRY.json")
                stats["official_themes"] += 1

    return errors, stats


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate GraphicsUI themes/ resource tree.")
    parser.add_argument("--check", action="store_true", help="Run validation checks.")
    _ = parser.parse_args()

    errors, stats = validate_themes_tree()
    if errors:
        for e in errors:
            print(f"[P29-05] FAIL: {e}", file=sys.stderr)
        return 1

    print(
        f"[P29-05] Themes resource tree validation PASS "
        f"(common_files={stats['common_files']}/{len(REQUIRED_COMMON_FILES)}, "
        f"official_themes={stats['official_themes']})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
