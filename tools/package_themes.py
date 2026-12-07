#!/usr/bin/env python3
"""GraphicsUI P30-05 선택형 테마 배포 패키징 도구.

지원 모드:
- minimal : Core 최소 안전 테마만 사용 (공식 테마 리소스 0개)
- default : 기본 GraphicsUI 현대/고대비 4종 + common
- selected: --themes 로 지정한 공식 테마만 포함 + common
- all     : 공식 테마 전량(57종) + common
- custom  : --custom-dir 사용자 정의 테마 디렉터리만 포함

지원 포맷:
- gcss: 원본 GCSS/GXML 리소스 배포
- aot : gui_resource_compiler로 사전 컴파일한 .gurc 바이너리 전용 배포 (원본 GCSS/GXML 제외)
- both: 원본 GCSS/GXML + .gurc AOT 동시 배포
"""

from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
from pathlib import Path

DEFAULT_THEMES = [
    "graphics.modern.dark",
    "graphics.modern.light",
    "graphics.high_contrast.dark",
    "graphics.high_contrast.light",
]


def dir_size_bytes(path: Path) -> int:
    total = 0
    if not path.exists():
        return 0
    for f in path.rglob("*"):
        if f.is_file():
            total += f.stat().st_size
    return total


def compile_theme_to_gurc(compiler_exe: Path, src_dir: Path, out_gurc: Path, theme_id: str) -> None:
    out_gurc.parent.mkdir(parents=True, exist_ok=True)
    proc = subprocess.run(
        [
            str(compiler_exe),
            "--input",
            str(src_dir),
            "--output-aot",
            str(out_gurc),
            "--bundle-id",
            f"theme.{theme_id}",
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"gui_resource_compiler failed for {theme_id}: {proc.stderr or proc.stdout}")


def package_themes(
    repo_root: Path,
    output_dir: Path,
    mode: str,
    asset_format: str,
    selected_themes: list[str],
    custom_dir: Path | None,
    compiler_exe: Path | None,
) -> dict:
    themes_root = repo_root / "themes"
    common_src = themes_root / "common"
    official_src = themes_root / "official"

    if output_dir.exists():
        shutil.rmtree(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)

    included_themes: list[str] = []

    if mode == "minimal":
        pass
    elif mode == "custom":
        if custom_dir is None or not custom_dir.is_dir():
            raise ValueError("--custom-dir must be an existing directory for custom mode")
        custom_id = custom_dir.name
        if asset_format in ("gcss", "both"):
            shutil.copytree(custom_dir, output_dir / "custom" / custom_id)
        if asset_format in ("aot", "both"):
            if compiler_exe is None or not compiler_exe.is_file():
                raise ValueError("--compiler is required for aot/both format")
            compile_theme_to_gurc(compiler_exe, custom_dir, output_dir / "aot" / f"{custom_id}.gurc", custom_id)
        included_themes.append(custom_id)
    else:
        if mode == "default":
            target_ids = list(DEFAULT_THEMES)
        elif mode == "selected":
            if not selected_themes:
                raise ValueError("--themes must specify at least one theme ID for selected mode")
            target_ids = list(dict.fromkeys(selected_themes))
        elif mode == "all":
            target_ids = sorted(p.name for p in official_src.iterdir() if p.is_dir())
        else:
            raise ValueError(f"Unknown mode: {mode}")

        for tid in target_ids:
            src_dir = official_src / tid
            if not src_dir.is_dir():
                raise ValueError(f"Official theme not found: {tid}")

        if asset_format in ("gcss", "both"):
            shutil.copytree(common_src, output_dir / "common")
            for tid in target_ids:
                shutil.copytree(official_src / tid, output_dir / "official" / tid)
        if asset_format in ("aot", "both"):
            if compiler_exe is None or not compiler_exe.is_file():
                raise ValueError("--compiler is required for aot/both format")
            for tid in target_ids:
                compile_theme_to_gurc(compiler_exe, official_src / tid, output_dir / "aot" / f"{tid}.gurc", tid)
        included_themes = target_ids

    total_bytes = dir_size_bytes(output_dir)
    manifest = {
        "schema_version": 1,
        "mode": mode,
        "format": asset_format,
        "theme_count": len(included_themes),
        "themes": included_themes,
        "total_bytes": total_bytes,
    }
    (output_dir / "theme_bundle_manifest.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    return manifest


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="GraphicsUI selective theme distribution packager (P30-05)")
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--mode", choices=["minimal", "default", "selected", "all", "custom"], required=True)
    parser.add_argument("--format", dest="asset_format", choices=["gcss", "aot", "both"], default="gcss")
    parser.add_argument("--themes", default="", help="Comma-separated official theme IDs for selected mode")
    parser.add_argument("--custom-dir", type=Path, default=None)
    parser.add_argument("--compiler", type=Path, default=None, help="Path to gui_resource_compiler executable")
    args = parser.parse_args(argv)

    selected = [t.strip() for t in args.themes.split(",") if t.strip()]
    manifest = package_themes(
        repo_root=args.repo_root,
        output_dir=args.output,
        mode=args.mode,
        asset_format=args.asset_format,
        selected_themes=selected,
        custom_dir=args.custom_dir,
        compiler_exe=args.compiler,
    )
    print(
        f"[P30-05] Packaged themes OK (mode={manifest['mode']}, format={manifest['format']}, "
        f"themes={manifest['theme_count']}, total_bytes={manifest['total_bytes']})"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
