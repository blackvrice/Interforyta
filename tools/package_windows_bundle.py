#!/usr/bin/env python3
"""P19-09: Windows 3종 제품 앱(IDE, Visual Designer, Game Runtime HUD) + 오프라인 GXML AOT +
재배치 가능(relocatable) GraphicsUI::Core SDK 포터블 배포 번들 패키저 및 클린 격리 검증기.
"""

from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

VERSION = "1.0.0"
GXML_TOOL_FILES = (
    "gxmlc.py",
    "gxml_schema.py",
    "gxml_core.py",
    "gcss_syntax.py",
    "gcss_core.py",
    "gxml_ir.py",
    "gxml_authoring.py",
    "gxml_designer.py",
    "gxml_language.py",
    "gxml_lsp.py",
    "dap_adapter.py",
)
APP_BINARIES = (
    "gui_sdk_ide.exe",
    "gui_sdk_designer.exe",
    "gui_sdk_game_hud.exe",
    "gui_sdk_controls_gallery.exe",
    "gui_sdk_code_editor.exe",
)
TEMPLATE_FILES = (
    "start_screen.gxml",
    "start_screen.gcss",
    "start_screen.model.json",
)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while chunk := f.read(65536):
            h.update(chunk)
    return h.hexdigest()


def git_head_sha(repo_root: Path) -> str:
    try:
        r = subprocess.run(
            ["git", "rev-parse", "HEAD"],
            cwd=repo_root,
            capture_output=True,
            text=True,
            timeout=10,
            check=True,
        )
        return r.stdout.strip()
    except Exception:
        return "unknown"


def verify_manifest(bundle_root: Path) -> tuple[bool, list[str]]:
    """번들 루트의 MANIFEST.sha256.json을 기준으로 누락·변조·경로 탈출·미등록 파일을 검증한다."""
    errors: list[str] = []
    manifest_path = bundle_root / "MANIFEST.sha256.json"
    if not manifest_path.is_file():
        return False, ["MANIFEST.sha256.json missing"]

    data = json.loads(manifest_path.read_text(encoding="utf-8"))
    entries = data.get("files", [])
    if not entries:
        return False, ["Manifest contains no files"]

    expected_paths: set[str] = {"MANIFEST.sha256.json"}
    root_resolved = bundle_root.resolve()

    for entry in entries:
        rel = str(entry["path"]).replace("\\", "/")
        if rel.startswith("/") or ".." in Path(rel).parts:
            errors.append(f"Invalid path traversal entry: {rel}")
            continue
        expected_paths.add(rel)
        target = (bundle_root / rel).resolve()
        if root_resolved not in target.parents:
            errors.append(f"Escaped bundle root: {rel}")
            continue
        if not target.is_file():
            errors.append(f"Missing file: {rel}")
            continue
        actual_size = target.stat().st_size
        if actual_size != int(entry["bytes"]):
            errors.append(f"Size mismatch for {rel}: expected {entry['bytes']}, got {actual_size}")
            continue
        actual_sha = sha256_file(target)
        if actual_sha != entry["sha256"]:
            errors.append(f"SHA-256 mismatch for {rel}")

    for actual in bundle_root.rglob("*"):
        if not actual.is_file():
            continue
        rel = actual.relative_to(bundle_root).as_posix()
        if rel not in expected_paths:
            errors.append(f"Unexpected unmanifested file: {rel}")

    return len(errors) == 0, errors


def build_bundle(
    repo_root: Path,
    build_dir: Path,
    out_dir: Path,
    cmake_exe: str,
) -> tuple[Path, Path, dict]:
    bundle_name = f"GraphicsUI-{VERSION}-win64"
    bundle_root = out_dir / bundle_name
    zip_path = out_dir / f"{bundle_name}.zip"

    if bundle_root.exists():
        shutil.rmtree(bundle_root)
    if zip_path.exists():
        zip_path.unlink()
    bundle_root.mkdir(parents=True, exist_ok=True)

    # 1) 3종 제품 바이너리 복사
    bin_dir = bundle_root / "bin"
    bin_dir.mkdir(parents=True, exist_ok=True)
    for exe in APP_BINARIES:
        src = build_dir / exe
        if not src.is_file():
            raise FileNotFoundError(f"Missing built binary: {src}")
        shutil.copy2(src, bin_dir / exe)

    # 2) 오프라인 GXML 0.2 AOT 컴파일러 세트 복사
    tools_dir = bundle_root / "tools"
    tools_dir.mkdir(parents=True, exist_ok=True)
    for name in GXML_TOOL_FILES:
        src = repo_root / "tools" / name
        if not src.is_file():
            raise FileNotFoundError(f"Missing GXML tool file: {src}")
        shutil.copy2(src, tools_dir / name)

    # 3) 오프라인 시작 화면 템플릿 복사 및 결정적 AOT IR(.guir) + 소스맵 생성
    tpl_dir = bundle_root / "templates" / "ide-start-screen"
    tpl_dir.mkdir(parents=True, exist_ok=True)
    for name in TEMPLATE_FILES:
        src = repo_root / "examples" / "ide" / "screens" / name
        if not src.is_file():
            raise FileNotFoundError(f"Missing template file: {src}")
        shutil.copy2(src, tpl_dir / name)
    subprocess.run(
        [
            sys.executable,
            "-B",
            str(tools_dir / "gxmlc.py"),
            "--compile-ir",
            "--markup",
            str(tpl_dir / "start_screen.gxml"),
            "--style",
            str(tpl_dir / "start_screen.gcss"),
            "--model",
            str(tpl_dir / "start_screen.model.json"),
            "--output",
            str(tpl_dir / "start_screen.guir"),
            "--source-map",
            str(tpl_dir / "start_screen.sourcemap.json"),
        ],
        cwd=bundle_root,
        check=True,
        capture_output=True,
        text=True,
    )

    # 4) 재배치 가능 GraphicsUI::Core CMake 설치 패키지 배치
    sdk_dir = bundle_root / "sdk"
    subprocess.run(
        [cmake_exe, "--install", str(build_dir), "--prefix", str(sdk_dir)],
        cwd=repo_root,
        check=True,
        capture_output=True,
        text=True,
    )

    # 5) 라이선스/의존성 고지 배치
    lic_dir = bundle_root / "licenses"
    lic_dir.mkdir(parents=True, exist_ok=True)
    for name in ("THIRD_PARTY_NOTICES.md", "dependencies.lock.json"):
        src = repo_root / name
        if not src.is_file():
            raise FileNotFoundError(f"Missing notice file: {src}")
        shutil.copy2(src, lic_dir / name)
    if (repo_root / "LICENSE").is_file():
        shutil.copy2(repo_root / "LICENSE", lic_dir / "LICENSE")

    # 6) 포터블 번들 README 작성
    readme = (
        f"GraphicsUI {VERSION} Portable Windows x64 Bundle\n"
        "================================================\n\n"
        "1. Native D3D12 Applications (bin/):\n"
        "   - bin\\gui_sdk_ide.exe templates\\ide-start-screen\n"
        "   - bin\\gui_sdk_designer.exe templates\\ide-start-screen\\start_screen.gxml templates\\ide-start-screen\\start_screen.gcss\n"
        "   - bin\\gui_sdk_game_hud.exe\n\n"
        "2. Offline GXML 0.2 AOT Compiler (tools/):\n"
        "   - python tools\\gxmlc.py --compile-ir --markup templates\\ide-start-screen\\start_screen.gxml "
        "--style templates\\ide-start-screen\\start_screen.gcss --model templates\\ide-start-screen\\start_screen.model.json "
        "--output out.guir\n\n"
        "3. Relocatable CMake SDK (sdk/):\n"
        "   - cmake -S <consumer> -B <build> -DCMAKE_PREFIX_PATH=<bundle_dir>/sdk\n"
        "   - find_package(GraphicsUI CONFIG REQUIRED) -> target_link_libraries(... GraphicsUI::Core)\n\n"
        "4. Licenses & Integrity:\n"
        "   - See licenses\\THIRD_PARTY_NOTICES.md, licenses\\dependencies.lock.json, and MANIFEST.sha256.json.\n"
    )
    (bundle_root / "README.txt").write_text(readme, encoding="utf-8", newline="\n")

    # 7) MANIFEST.sha256.json 생성 (정렬된 결정적 목록)
    file_entries: list[dict] = []
    for p in sorted(bundle_root.rglob("*")):
        if not p.is_file():
            continue
        rel = p.relative_to(bundle_root).as_posix()
        file_entries.append(
            {
                "path": rel,
                "bytes": p.stat().st_size,
                "sha256": sha256_file(p),
            }
        )

    manifest = {
        "schema_version": 1,
        "bundle_name": bundle_name,
        "version": VERSION,
        "git_head": git_head_sha(repo_root),
        "packaged_at_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "platform": platform.platform(),
        "file_count": len(file_entries),
        "total_bytes": sum(e["bytes"] for e in file_entries),
        "files": file_entries,
    }
    (bundle_root / "MANIFEST.sha256.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8",
        newline="\n",
    )

    # 8) Zip 아카이브 생성
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for p in sorted(bundle_root.rglob("*")):
            if p.is_file():
                arcname = f"{bundle_name}/{p.relative_to(bundle_root).as_posix()}"
                zf.write(p, arcname=arcname)

    return bundle_root, zip_path, manifest


def verify_clean_bundle(
    zip_path: Path,
    vcvars_bat: str,
    cmake_exe: str,
    ctest_exe: str,
    ninja_exe: str,
) -> dict:
    """zip 아카이브를 클린 임시 디렉터리로 해제해 무결성·3종 앱·오프라인 AOT·재배치 SDK 소비자·변조 거부를 검증한다."""
    checks: dict[str, dict] = {}
    with tempfile.TemporaryDirectory(prefix="graphicsui_clean_bundle_") as tmp:
        tmp_root = Path(tmp)
        user_data_sentinel = tmp_root / "user_data_keep.txt"
        user_data_sentinel.write_text("must survive uninstall\n", encoding="utf-8")

        extract_dir = tmp_root / "installed"
        with zipfile.ZipFile(zip_path, "r") as zf:
            zf.extractall(extract_dir)

        bundle_dirs = [p for p in extract_dir.iterdir() if p.is_dir()]
        assert len(bundle_dirs) == 1
        b = bundle_dirs[0]

        # Check 1: SHA-256 매니페스트 무결성
        ok_m, errs_m = verify_manifest(b)
        checks["manifest_integrity"] = {"pass": ok_m, "errors": errs_m}

        # Check 2: 3종 앱 WARP 검증 (CWD = 격리된 번들 디렉터리)
        for key, cmd in [
            ("ide_warp", [str(b / "bin" / "gui_sdk_ide.exe"), "--verify", "--warp"]),
            (
                "designer_start_screen_warp",
                [
                    str(b / "bin" / "gui_sdk_designer.exe"),
                    "--verify-file",
                    str(b / "templates" / "ide-start-screen" / "start_screen.gxml"),
                    str(b / "templates" / "ide-start-screen" / "start_screen.gcss"),
                    "--warp",
                ],
            ),
            ("game_hud_warp", [str(b / "bin" / "gui_sdk_game_hud.exe"), "--verify", "--warp"]),
        ]:
            proc = subprocess.run(cmd, cwd=b, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=60)
            checks[key] = {
                "pass": proc.returncode == 0 and ("PASS" in proc.stdout),
                "returncode": proc.returncode,
                "stdout": proc.stdout.strip()[:240],
            }

        # Check 3: 물리 GPU 숨김 HWND 기동 스모크 (IDE)
        hw_proc = subprocess.run(
            [str(b / "bin" / "gui_sdk_ide.exe"), str(b / "templates" / "ide-start-screen"), "--bench-idle-ms", "250"],
            cwd=b,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=60,
        )
        checks["ide_hardware_swapchain_smoke"] = {
            "pass": hw_proc.returncode == 0 and ("STARTUP_IDLE_BENCH PASS" in hw_proc.stdout),
            "returncode": hw_proc.returncode,
            "stdout": hw_proc.stdout.strip()[:240],
        }

        # Check 4: 번들 내 오프라인 GXML AOT 재컴파일 동치성 (-B로 __pycache__ 생성 방지)
        rebuilt_guir = tmp_root / "rebuilt.guir"
        aot_proc = subprocess.run(
            [
                sys.executable,
                "-B",
                str(b / "tools" / "gxmlc.py"),
                "--compile-ir",
                "--markup",
                str(b / "templates" / "ide-start-screen" / "start_screen.gxml"),
                "--style",
                str(b / "templates" / "ide-start-screen" / "start_screen.gcss"),
                "--model",
                str(b / "templates" / "ide-start-screen" / "start_screen.model.json"),
                "--output",
                str(rebuilt_guir),
            ],
            cwd=b,
            capture_output=True,
            text=True,
            timeout=30,
        )
        same_ir = (
            aot_proc.returncode == 0
            and rebuilt_guir.is_file()
            and sha256_file(rebuilt_guir) == sha256_file(b / "templates" / "ide-start-screen" / "start_screen.guir")
        )
        checks["offline_gxml_aot_parity"] = {"pass": same_ir, "returncode": aot_proc.returncode}

        # Check 5: 재배치된(relocated) sdk/ 대상 독립 find_package(GraphicsUI) 소비자 빌드/테스트
        consumer_src = b / "sdk" / "share" / "GraphicsUI" / "examples" / "snapshot"
        consumer_build = tmp_root / "relocated_consumer_build"
        sdk_prefix = (b / "sdk").resolve().as_posix()
        bat_path = tmp_root / "verify_consumer.bat"
        bat_path.write_text(
            "@echo off\r\n"
            f'call "{vcvars_bat}" >nul\r\n'
            f'"{cmake_exe}" -S "{consumer_src}" -B "{consumer_build}" -G Ninja '
            f'-DCMAKE_MAKE_PROGRAM="{ninja_exe}" -DCMAKE_BUILD_TYPE=Release '
            f'-DCMAKE_PREFIX_PATH="{sdk_prefix}"\r\n'
            "if errorlevel 1 exit /b 1\r\n"
            f'"{cmake_exe}" --build "{consumer_build}" -j 8\r\n'
            "if errorlevel 1 exit /b 1\r\n"
            f'"{ctest_exe}" --test-dir "{consumer_build}" --output-on-failure\r\n'
            "if errorlevel 1 exit /b 1\r\n",
            encoding="utf-8",
        )
        cons_proc = subprocess.run(["cmd", "/c", str(bat_path)], cwd=tmp_root, capture_output=True, text=True, timeout=120)
        checks["relocated_sdk_consumer"] = {
            "pass": cons_proc.returncode == 0 and ("100% tests passed" in cons_proc.stdout),
            "returncode": cons_proc.returncode,
            "stdout_tail": cons_proc.stdout.strip()[-240:],
        }

        # Check 6: 변조(Tamper) 네거티브 검출
        readme_path = b / "README.txt"
        readme_path.write_bytes(readme_path.read_bytes() + b"TAMPERED")
        ok_tamper, errs_tamper = verify_manifest(b)
        checks["tamper_detection_negative"] = {
            "pass": (not ok_tamper) and len(errs_tamper) > 0,
            "detected_errors": errs_tamper[:3],
        }

        # Check 7: 언인스톨(삭제) 시 사용자 데이터 경계 보존
        shutil.rmtree(extract_dir)
        checks["uninstall_data_boundary"] = {
            "pass": (not extract_dir.exists()) and user_data_sentinel.is_file() and (
                user_data_sentinel.read_text(encoding="utf-8") == "must survive uninstall\n"
            )
        }

    return {
        "all_passed": all(v["pass"] for v in checks.values()),
        "checks": checks,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Package and verify Windows portable GraphicsUI bundle")
    parser.add_argument("--build-dir", default="out/p15-18-sdk-win")
    parser.add_argument("--out-dir", default="out/p19-09-dist")
    parser.add_argument("--receipt-out", default="benchmarks/results/phase19/2026-12-01/win-portable-bundle-01/bundle_verification_receipt.json")
    parser.add_argument("--verify-clean", action="store_true")
    parser.add_argument("--vcvars", default=r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat")
    parser.add_argument("--cmake", default=r"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe")
    parser.add_argument("--ctest", default=r"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe")
    parser.add_argument("--ninja", default=r"C:\Users\black\AppData\Local\Programs\CLion\bin\ninja\win\x64\ninja.exe")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    build_dir = (repo_root / args.build_dir).resolve()
    out_dir = (repo_root / args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    bundle_root, zip_path, manifest = build_bundle(repo_root, build_dir, out_dir, args.cmake)
    zip_sha = sha256_file(zip_path)
    zip_bytes = zip_path.stat().st_size
    print(f"[P19-09] Packaged {bundle_root} ({manifest['file_count']} files, {manifest['total_bytes']} bytes)")
    print(f"[P19-09] Archive {zip_path} ({zip_bytes} bytes, sha256={zip_sha[:16]}...)")

    verification = None
    if args.verify_clean:
        verification = verify_clean_bundle(zip_path, args.vcvars, args.cmake, args.ctest, args.ninja)
        for name, info in verification["checks"].items():
            print(f"  - {name}: {'PASS' if info['pass'] else 'FAIL'}")

    receipt_path = (repo_root / args.receipt_out).resolve()
    receipt_path.parent.mkdir(parents=True, exist_ok=True)
    receipt = {
        "schema_version": 1,
        "task_id": "P19-09",
        "parent_task_ids": ["P19-02", "P19-07"],
        "recorded_at_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "git_head": manifest["git_head"],
        "bundle": {
            "name": manifest["bundle_name"],
            "version": manifest["version"],
            "file_count": manifest["file_count"],
            "uncompressed_bytes": manifest["total_bytes"],
            "zip_bytes": zip_bytes,
            "zip_sha256": zip_sha,
        },
        "clean_verification": verification,
    }
    receipt_path.write_text(json.dumps(receipt, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"[P19-09] Wrote receipt {receipt_path}")

    if verification is not None and not verification["all_passed"]:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
