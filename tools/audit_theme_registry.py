#!/usr/bin/env python3
"""P29-00: 공식 테마 ID 정본(docs/THEME_ID_REGISTRY.json)과 C++ 소스 일치 감사 도구."""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REGISTRY_PATH = ROOT / "docs" / "THEME_ID_REGISTRY.json"
THEME_ENGINE_CPP = ROOT / "src" / "core" / "theme_engine.cpp"
OFFICIAL_THEMES_CPP = ROOT / "src" / "core" / "official_themes.cpp"


def extract_cpp_theme_ids() -> tuple[list[str], list[str]]:
    """C++ 소스에서 정적 등록 테마 ID와 동적 팩토리 테마 ID를 추출한다."""
    te_txt = THEME_ENGINE_CPP.read_text(encoding="utf-8")
    ot_txt = OFFICIAL_THEMES_CPP.read_text(encoding="utf-8")

    stage1 = re.findall(r'p\.id\s*=\s*"([^"]+)"', te_txt)

    # official_themes.cpp의 정적 테마 ID 추출 (동적 삼항식 제외).
    static_ot: list[str] = []
    for m in re.finditer(r'(?:\.id\s*=\s*|makeCustomPaletteTheme\(\s*)"([a-z0-9_]+\.[a-z0-9_.]+)"', ot_txt):
        tid = m.group(1)
        if tid.startswith("material3.dynamic."):
            continue
        static_ot.append(tid)

    dynamic_ot = re.findall(r'"(material3\.dynamic\.(?:light|dark))"', ot_txt)
    return stage1 + static_ot, sorted(set(dynamic_ot))


def audit_registry() -> list[str]:
    """정본 JSON과 C++ 소스의 일치 여부, 중복, 그룹 매핑을 검증한다."""
    errors: list[str] = []
    data = json.loads(REGISTRY_PATH.read_text(encoding="utf-8"))

    reg_static = [entry["id"] for entry in data["static_themes"]]
    reg_dynamic = [entry["id"] for entry in data["dynamic_themes"]]
    reg_all = reg_static + reg_dynamic

    # 1) 중복 ID 검사.
    if len(reg_all) != len(set(reg_all)):
        errors.append("Duplicate theme IDs detected in THEME_ID_REGISTRY.json")

    # 2) 요약 카운트 일치 검사.
    summary = data["summary"]
    if summary["static_registered_count"] != len(reg_static):
        errors.append(f"static_registered_count mismatch: {summary['static_registered_count']} != {len(reg_static)}")
    if summary["dynamic_factory_count"] != len(reg_dynamic):
        errors.append(f"dynamic_factory_count mismatch: {summary['dynamic_factory_count']} != {len(reg_dynamic)}")
    if summary["total_canonical_ids"] != len(reg_all):
        errors.append(f"total_canonical_ids mismatch: {summary['total_canonical_ids']} != {len(reg_all)}")

    # 3) C++ 소스 1:1 대조 검사.
    cpp_static, cpp_dynamic = extract_cpp_theme_ids()
    if sorted(reg_static) != sorted(cpp_static):
        missing = sorted(set(cpp_static) - set(reg_static))
        extra = sorted(set(reg_static) - set(cpp_static))
        errors.append(f"Static theme ID mismatch vs C++: missing={missing}, extra={extra}")
    if sorted(reg_dynamic) != sorted(cpp_dynamic):
        errors.append(f"Dynamic theme ID mismatch vs C++: {sorted(reg_dynamic)} != {sorted(cpp_dynamic)}")

    # 4) 모든 별칭 대상이 유효한 정본 ID인지 검사.
    reg_set = set(reg_all)
    for alias, target in data.get("aliases", {}).items():
        if target not in reg_set:
            errors.append(f"Alias '{alias}' points to unknown theme ID '{target}'")

    # 5) 그룹 A~G 완전성 검사.
    valid_groups = {"A", "B", "C", "D", "E", "F", "G"}
    for entry in data["static_themes"] + data["dynamic_themes"]:
        if entry.get("group") not in valid_groups:
            errors.append(f"Invalid group for theme '{entry['id']}': {entry.get('group')}")

    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Audit GraphicsUI canonical official theme ID registry.")
    parser.add_argument("--check", action="store_true", help="Verify registry against C++ sources.")
    args = parser.parse_args()

    errors = audit_registry()
    if errors:
        for err in errors:
            print(f"[P29-00] FAIL: {err}", file=sys.stderr)
        return 1

    data = json.loads(REGISTRY_PATH.read_text(encoding="utf-8"))
    s = data["summary"]
    print(
        f"[P29-00] Theme ID registry audit PASS "
        f"(static={s['static_registered_count']}, dynamic={s['dynamic_factory_count']}, "
        f"total={s['total_canonical_ids']}, duplicates=0)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
