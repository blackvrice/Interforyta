#!/usr/bin/env python3
"""P19-11: docs/PUBLIC_API_INVENTORY.json 기반 오프라인 API 레퍼런스 생성기 및 문서 링크 무결성 검증기."""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

DOMAIN_GROUPS: tuple[tuple[str, set[str]], ...] = (
    (
        "1. Foundation, Tree, State & Resources",
        {
            "core.hpp",
            "component_tree.hpp",
            "state_store.hpp",
            "resources.hpp",
            "document.hpp",
            "document_ir.hpp",
            "semantic_tree.hpp",
            "inspection.hpp",
        },
    ),
    (
        "2. Layout, Style, Render, Animation & Text",
        {
            "layout.hpp",
            "style.hpp",
            "render.hpp",
            "animation.hpp",
            "text.hpp",
            "input_dispatcher.hpp",
            "application_host.hpp",
        },
    ),
    (
        "3. Advanced UI Controls & Virtualization",
        {
            "controls.hpp",
            "scroll.hpp",
            "data_views.hpp",
            "multi_selection.hpp",
            "virtual_canvas.hpp",
            "overlay.hpp",
            "dialog_tooltip.hpp",
            "command_bars.hpp",
            "docking.hpp",
            "splitter_tabs.hpp",
            "drag_drop.hpp",
            "property_grid.hpp",
            "node_graph.hpp",
        },
    ),
    (
        "4. Text & Code Editing Engine",
        {
            "text_document.hpp",
            "code_editor.hpp",
            "syntax.hpp",
            "language_service.hpp",
            "workspace_index.hpp",
        },
    ),
    (
        "5. IDE, Visual Designer & Game Runtime Models",
        {
            "ide_workspace.hpp",
            "build_pipeline.hpp",
            "terminal_git.hpp",
            "debugger_dap.hpp",
            "profiler.hpp",
            "package_catalog.hpp",
            "designer_engine.hpp",
            "game_runtime.hpp",
        },
    ),
)

MD_LINK_RE = re.compile(r"\[[^\]]+\]\(([^)]+)\)")


def render_api_reference(inventory: dict) -> str:
    by_name = {Path(h["header"]).name: h for h in inventory["headers"]}
    assigned: set[str] = set()

    lines = [
        "# GraphicsUI::Core 오프라인 API 레퍼런스",
        "",
        "> **자동 생성 문서:** [PUBLIC_API_INVENTORY.json](PUBLIC_API_INVENTORY.json)에서 `py tools/generate_api_docs.py --write`로 생성됩니다.",
        "",
        f"- **패키지 / 타깃:** `{inventory['package']}` / `{inventory['target']}` (`namespace {inventory['namespace']}`)",
        f"- **버전:** `{inventory['version']}` (기본 SDK 모드: `{inventory['sdk_default_mode']}`)",
        f"- **공개 헤더 수:** `{inventory['header_count']}`개 · **공개 심볼 수:** `{inventory['symbol_count']}`개",
        "- **관련 문서:** [빠른 시작 튜토리얼](QUICKSTART_TUTORIAL.md) · [지원 매트릭스 및 마이그레이션](MIGRATION_AND_SUPPORT.md) · [API/ABI/SemVer 정책](P19_API_ABI_SEMVER_POLICY.md)",
        "",
    ]

    def append_header_section(hdr: dict) -> None:
        header_rel = hdr["header"]
        file_link = f"../include/{header_rel}"
        syms = hdr["symbols"]
        lines.append(f"### [`<{header_rel}>`]({file_link}) ({len(syms)} symbols)")
        lines.append("")
        if not syms:
            lines.append("- *(헤더 전용 유틸리티 또는 전방 선언)*")
        else:
            grouped: dict[str, list[str]] = {}
            for s in syms:
                grouped.setdefault(s["kind"], []).append(f"`{s['name']}`")
            for kind in ("class", "struct", "enum_class", "using"):
                if kind in grouped:
                    lines.append(f"- **{kind}:** " + ", ".join(grouped[kind]))
        lines.append("")

    for title, names in DOMAIN_GROUPS:
        present = [n for n in sorted(names) if n in by_name]
        if not present:
            continue
        lines.append(f"## {title}")
        lines.append("")
        for n in present:
            assigned.add(n)
            append_header_section(by_name[n])

    remaining = sorted(set(by_name.keys()) - assigned)
    if remaining:
        lines.append("## 6. Additional Public Headers")
        lines.append("")
        for n in remaining:
            append_header_section(by_name[n])

    return "\n".join(lines).rstrip() + "\n"


def check_markdown_links(doc_paths: list[Path]) -> list[str]:
    """문서 내 모든 상대 경로 Markdown 링크가 실제 파일로 존재하는지 검증한다."""
    errors: list[str] = []
    for doc in doc_paths:
        if not doc.is_file():
            errors.append(f"Missing documentation file: {doc}")
            continue
        text = doc.read_text(encoding="utf-8")
        # 코드 펜스 내부는 링크 검사에서 제외한다.
        in_fence = False
        for lineno, line in enumerate(text.splitlines(), start=1):
            if line.strip().startswith("```"):
                in_fence = not in_fence
                continue
            if in_fence:
                continue
            for m in MD_LINK_RE.finditer(line):
                target = m.group(1).strip()
                if not target or target.startswith(("http://", "https://", "mailto:", "#")):
                    continue
                path_part = target.split("#", 1)[0]
                if not path_part:
                    continue
                resolved = (doc.parent / path_part).resolve()
                if not resolved.exists():
                    errors.append(f"{doc.name}:{lineno}: broken link -> '{target}'")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate and verify offline GraphicsUI API reference and doc links")
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parent.parent)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write", action="store_true", help="Write docs/API_REFERENCE.md")
    mode.add_argument("--check", action="store_true", help="Verify docs/API_REFERENCE.md sync and doc links")
    args = parser.parse_args()

    repo_root = args.repo_root.resolve()
    inv_path = repo_root / "docs" / "PUBLIC_API_INVENTORY.json"
    api_ref_path = repo_root / "docs" / "API_REFERENCE.md"

    if not inv_path.is_file():
        print(f"ERROR: Missing {inv_path}", file=sys.stderr)
        return 1

    inventory = json.loads(inv_path.read_text(encoding="utf-8"))
    rendered = render_api_reference(inventory)

    if args.write:
        api_ref_path.write_text(rendered, encoding="utf-8", newline="\n")
        print(
            f"[P19-11] Wrote {api_ref_path} "
            f"(headers={inventory['header_count']}, symbols={inventory['symbol_count']})"
        )
        return 0

    if not api_ref_path.is_file():
        print(f"ERROR: Missing {api_ref_path}. Run with --write.", file=sys.stderr)
        return 1
    if api_ref_path.read_text(encoding="utf-8") != rendered:
        print("ERROR: docs/API_REFERENCE.md is out of sync with docs/PUBLIC_API_INVENTORY.json", file=sys.stderr)
        return 1

    docs_to_verify = [
        api_ref_path,
        repo_root / "docs" / "QUICKSTART_TUTORIAL.md",
        repo_root / "docs" / "MIGRATION_AND_SUPPORT.md",
        repo_root / "docs" / "P19_API_ABI_SEMVER_POLICY.md",
    ]
    link_errors = check_markdown_links(docs_to_verify)
    if link_errors:
        for e in link_errors:
            print(f"ERROR: {e}", file=sys.stderr)
        return 1

    print(f"[P19-11] Offline docs & link audit PASS ({len(docs_to_verify)} docs verified, 0 broken links)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
