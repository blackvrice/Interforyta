#!/usr/bin/env python3
"""P19-10: GraphicsUI::Core 공개 API 인벤토리 추출기 및 모듈 경계·의존성·라이선스·CP949 안전성 감사기."""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

FORBIDDEN_INCLUDES = (
    "windows.h",
    "windowsx.h",
    "d3d12.h",
    "dxgi",
    "dwrite.h",
    "vulkan/",
    "x11/",
    "xcb/",
    "appkit/",
    "metal/",
    "qwidget",
    "imgui.h",
    "skcanvas.h",
)

FORBIDDEN_NATIVE_TOKENS = (
    "HWND",
    "HINSTANCE",
    "ID3D12Device",
    "ID3D12CommandQueue",
    "VkInstance",
    "VkDevice",
    "MTLDevice",
)

DECL_PATTERNS = (
    ("class", re.compile(r"^\s*class\s+(?:[A-Z0-9_]+\s+)?([A-Za-z_][A-Za-z0-9_]*)\s*(?::|\{)")),
    ("struct", re.compile(r"^\s*struct\s+(?:[A-Z0-9_]+\s+)?([A-Za-z_][A-Za-z0-9_]*)\s*(?::|\{)")),
    ("enum_class", re.compile(r"^\s*enum\s+class\s+([A-Za-z_][A-Za-z0-9_]*)\b")),
    ("using", re.compile(r"^\s*using\s+([A-Za-z_][A-Za-z0-9_]*)\s*=")),
)

INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')


def extract_cmake_version(cmake_path: Path) -> str:
    text = cmake_path.read_text(encoding="utf-8")
    m = re.search(r"project\s*\(\s*GraphicsUI\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)", text)
    if not m:
        raise ValueError("Could not find project(GraphicsUI VERSION X.Y.Z) in CMakeLists.txt")
    return m.group(1)


def scan_core_header(path: Path) -> tuple[dict, list[str]]:
    """단일 공개 Core 헤더의 API 선언 목록과 경계/CP949 위반 목록을 반환한다."""
    errors: list[str] = []
    rel_name = path.name
    text = path.read_text(encoding="utf-8")
    lines = text.splitlines()

    includes: list[str] = []
    symbols: list[dict[str, str]] = []
    seen_symbols: set[tuple[str, str]] = set()
    in_detail_ns = False
    brace_depth = 0
    detail_depth = -1

    for lineno, line in enumerate(lines, start=1):
        # 1) MSVC 비-/utf-8 CP949 호환성: // 주석 줄이 비-ASCII 문자로 끝나면 다음 줄이 주석에 삼켜질 수 있다.
        stripped = line.rstrip()
        if "//" in stripped:
            comment_pos = stripped.find("//")
            comment_part = stripped[comment_pos:]
            if comment_part and ord(comment_part[-1]) >= 0x80:
                errors.append(
                    f"{rel_name}:{lineno}: CP949 hazard — line comment ends with non-ASCII character '{comment_part[-1]}'"
                )

        # 2) 금지된 OS/GPU/외부 UI 헤더 include 검사
        inc_m = INCLUDE_RE.match(line)
        if inc_m:
            inc = inc_m.group(1)
            includes.append(inc)
            low = inc.lower()
            for bad in FORBIDDEN_INCLUDES:
                if bad in low:
                    errors.append(f"{rel_name}:{lineno}: forbidden OS/GPU/UI include <{inc}> in public Core header")

        # 3) 금지된 네이티브 OS/GPU 타입 토큰 노출 검사 (주석 제외 코드 영역)
        code_part = line.split("//", 1)[0]
        for tok in FORBIDDEN_NATIVE_TOKENS:
            if re.search(rf"\b{tok}\b", code_part):
                errors.append(f"{rel_name}:{lineno}: forbidden native type '{tok}' exposed in public Core header")

        # 4) detail 네임스페이스 추적 및 최상위 공개 타입/별칭 추출
        if re.search(r"\bnamespace\s+detail\b", code_part):
            in_detail_ns = True
            detail_depth = brace_depth

        if not in_detail_ns and brace_depth <= 1:
            for kind, pat in DECL_PATTERNS:
                m = pat.match(code_part)
                if m:
                    sym = m.group(1)
                    if sym != "detail" and (kind, sym) not in seen_symbols:
                        seen_symbols.add((kind, sym))
                        symbols.append({"kind": kind, "name": sym})

        brace_depth += code_part.count("{") - code_part.count("}")
        if in_detail_ns and brace_depth <= detail_depth:
            in_detail_ns = False
            detail_depth = -1

    symbols.sort(key=lambda s: (s["name"], s["kind"]))
    return {
        "header": f"graphics-ui/core/{rel_name}",
        "includes": includes,
        "symbols": symbols,
    }, errors


def audit_repository(repo_root: Path) -> tuple[dict, list[str]]:
    errors: list[str] = []
    cmake_path = repo_root / "CMakeLists.txt"
    version = extract_cmake_version(cmake_path)
    cmake_text = cmake_path.read_text(encoding="utf-8")

    # SDK 기본 SNAPSHOT pin 계약 확인
    if 'set(GUI_SDK_MODE "SNAPSHOT"' not in cmake_text:
        errors.append('CMakeLists.txt: default GUI_SDK_MODE must remain "SNAPSHOT"')

    # dependencies.lock.json 및 THIRD_PARTY_NOTICES.md 감사
    lock_path = repo_root / "dependencies.lock.json"
    notices_path = repo_root / "THIRD_PARTY_NOTICES.md"
    lock_info: dict[str, object] = {}
    if not lock_path.is_file():
        errors.append("Missing dependencies.lock.json")
    else:
        try:
            lock_data = json.loads(lock_path.read_text(encoding="utf-8"))
            lock_info = {
                "keys": sorted(lock_data.keys()),
                "present": True,
            }
        except Exception as exc:
            errors.append(f"Invalid dependencies.lock.json: {exc}")

    if not notices_path.is_file() or notices_path.stat().st_size < 100:
        errors.append("Missing or empty THIRD_PARTY_NOTICES.md")

    core_dir = repo_root / "include" / "graphics-ui" / "core"
    headers_inventory: list[dict] = []
    total_symbols = 0
    for hpath in sorted(core_dir.glob("*.hpp")):
        info, h_errs = scan_core_header(hpath)
        headers_inventory.append(info)
        total_symbols += len(info["symbols"])
        errors.extend(h_errs)

    inventory = {
        "schema_version": 1,
        "package": "GraphicsUI",
        "target": "GraphicsUI::Core",
        "namespace": "graphics_ui::core",
        "version": version,
        "sdk_default_mode": "SNAPSHOT",
        "header_count": len(headers_inventory),
        "symbol_count": total_symbols,
        "dependency_lock": lock_info,
        "third_party_notices": notices_path.name if notices_path.is_file() else None,
        "headers": headers_inventory,
    }
    return inventory, errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Audit GraphicsUI::Core public API inventory and boundaries")
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--inventory", type=Path, default=None)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write", action="store_true", help="Write docs/PUBLIC_API_INVENTORY.json")
    mode.add_argument("--check", action="store_true", help="Verify boundaries and match docs/PUBLIC_API_INVENTORY.json")
    args = parser.parse_args()

    repo_root = args.repo_root.resolve()
    inv_path = args.inventory.resolve() if args.inventory else (repo_root / "docs" / "PUBLIC_API_INVENTORY.json")

    inventory, errors = audit_repository(repo_root)
    if errors:
        for e in errors:
            print(f"ERROR: {e}", file=sys.stderr)
        return 1

    rendered = json.dumps(inventory, indent=2, ensure_ascii=False) + "\n"
    if args.write:
        inv_path.parent.mkdir(parents=True, exist_ok=True)
        inv_path.write_text(rendered, encoding="utf-8", newline="\n")
        print(
            f"[P19-10] Wrote {inv_path} "
            f"(version={inventory['version']}, headers={inventory['header_count']}, symbols={inventory['symbol_count']})"
        )
        return 0

    if not inv_path.is_file():
        print(f"ERROR: Missing inventory file {inv_path}. Run with --write first.", file=sys.stderr)
        return 1
    existing = inv_path.read_text(encoding="utf-8")
    if existing != rendered:
        print(f"ERROR: Public API inventory drift detected in {inv_path}. Run with --write to update.", file=sys.stderr)
        return 1

    print(
        f"[P19-10] Public API audit PASS "
        f"(version={inventory['version']}, headers={inventory['header_count']}, symbols={inventory['symbol_count']}, violations=0)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
