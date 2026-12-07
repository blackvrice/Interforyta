"""Canonical GraphicsUI development registry and generated status views."""
from __future__ import annotations

import argparse
from collections import Counter
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
REGISTRY = DOCS / "DEVELOPMENT_TASKS.json"
STATES = {"done": "완료", "active": "진행중", "planned": "미진행",
          "blocked": "차단", "qa_pending": "QA 대기"}
LEGACY_LABELS = {"done": "완료", "active": "진행중", "planned": "미진행",
                 "blocked": "진행중", "qa_pending": "진행중"}
LEGACY_ROW = re.compile(r"^\| (P\d+-\d+) \| (완료|진행중|미진행) \| (.*)$", re.M)
FIELDS = ("title", "scope", "acceptance", "tests", "status_detail")


def load_registry(path=REGISTRY):
    return json.loads(path.read_text(encoding="utf-8"))


def legacy_rows(markdown):
    """The old table stays a historical description and generated status projection."""
    rows = {}
    for match in LEGACY_ROW.finditer(markdown):
        task_id, status, details = match.groups()
        if task_id in rows:
            raise ValueError(f"duplicate legacy row: {task_id}")
        rows[task_id] = (status, details)
    return rows


def validate(data):
    if data.get("schema_version") != 1:
        raise ValueError("unsupported registry schema")
    phases = data["phases"]
    required_phases = {f"P{i}" for i in range(11, 20)}
    if not required_phases.issubset(set(phases)) or any(
        not re.fullmatch(r"P\d+", p) or int(p[1:]) < 11 for p in phases
    ):
        raise ValueError("P11-P19 phases required (optional P20+ allowed)")
    tasks, legacy = data["tasks"], data["legacy"]
    by_id = {}
    for task in legacy + tasks:
        task_id = task["id"]
        if task_id in by_id or not re.fullmatch(r"P\d+-\d+", task_id):
            raise ValueError(f"invalid or duplicate ID: {task_id}")
        if not task.get("title") or task["status"] not in STATES:
            raise ValueError(f"{task_id}: status/title missing")
        by_id[task_id] = task
    if len(legacy) != 105 or any(int(t["id"].split("-")[0][1:]) > 10 for t in legacy):
        raise ValueError("legacy P0-P10 inventory must preserve 105 IDs")
    for task in tasks:
        task_id = task["id"]
        if task.get("phase") != task_id.split("-")[0] or task["phase"] not in phases:
            raise ValueError(f"{task_id}: phase mismatch")
        if any(not isinstance(task.get(key), str) or not task[key].strip() for key in FIELDS):
            raise ValueError(f"{task_id}: required field missing")
        if not isinstance(task["prerequisites"], list) or len(set(task["prerequisites"])) != len(task["prerequisites"]):
            raise ValueError(f"{task_id}: invalid prerequisites")
        if not isinstance(task["evidence"], list) or any(not isinstance(p, str) or not p for p in task["evidence"]):
            raise ValueError(f"{task_id}: invalid evidence")
        if task["status"] in ("done", "qa_pending") and not task["evidence"]:
            raise ValueError(f"{task_id}: evidence required")
        if task["status"] in ("blocked", "qa_pending") and not task.get("blocked_conditions"):
            raise ValueError(f"{task_id}: remaining conditions required")
        for dep in task["prerequisites"]:
            if dep not in by_id:
                raise ValueError(f"{task_id}: unknown prerequisite {dep}")
            if task["status"] == "done" and by_id[dep]["status"] != "done":
                raise ValueError(f"{task_id}: incomplete prerequisite {dep}")
    visiting, visited = set(), set()

    def visit(task_id):
        if task_id in visiting:
            raise ValueError(f"dependency cycle: {task_id}")
        if task_id in visited:
            return
        visiting.add(task_id)
        for dep in by_id[task_id].get("prerequisites", []):
            visit(dep)
        visiting.remove(task_id)
        visited.add(task_id)

    for task_id in by_id:
        visit(task_id)
    new_ids = {t["id"] for t in tasks}
    legacy_ids = {t["id"] for t in legacy}
    upstream = data["upstream"]
    if set(upstream) != {f"GUI-UP-{i:02}" for i in range(1, 15)}:
        raise ValueError("GUI-UP-01~14 must all be mapped")
    required_legacy = {"P9-06", "P9-07"} | {f"P10-{i:02}" for i in range(1, 9)}
    links = data["legacy_links"]
    if not required_legacy <= set(links) <= legacy_ids:
        raise ValueError("legacy bridge IDs missing or invalid")
    for source, targets in list(upstream.items()) + list(links.items()):
        if not targets or len(set(targets)) != len(targets) or not set(targets) <= new_ids:
            raise ValueError(f"invalid mapping: {source}")
    focus, active = data.get("focus"), data.get("active_task")
    if focus is not None and (focus not in new_ids or by_id[focus]["status"] == "done"):
        raise ValueError("focus must identify an unfinished expansion task")
    actual_active = [t["id"] for t in tasks if t["status"] == "active"]
    if actual_active != ([] if active is None else [active]):
        raise ValueError("active_task must exactly match the single active expansion task")
    return by_id


def escape(value):
    return str(value).replace("|", "\\|").replace("\n", " ")


def unmet(task, by_id):
    return [d for d in task["prerequisites"] if by_id[d]["status"] != "done"]


def ready_tasks(data, by_id):
    # Dependency readiness never claims equipment, permission or CI readiness.
    return [t for t in data["tasks"] if t["status"] == "planned" and not unmet(t, by_id)]


def badge(task, by_id, active):
    if task["id"] == active:
        return "▶ 실제 진행중"
    if task["status"] == "planned":
        return "미진행(선행 대기)" if unmet(task, by_id) else "미진행(착수 가능)"
    return STATES[task["status"]]


def evidence_links(task):
    if not task["evidence"]:
        return "미확보"
    return " · ".join(f"[{escape(path)}]({path})" for path in task["evidence"])


def phase_range_label(data):
    nums = sorted(int(p[1:]) for p in data["phases"])
    return f"P{nums[0]}~P{nums[-1]}" if nums else "P11~P19"


def expansion(data, by_id):
    span = phase_range_label(data)
    lines = [f"# GraphicsUI 확장 개발 로드맵 — {span}",
             "", "**자동 생성:** `docs/DEVELOPMENT_TASKS.json` · `tools/development_roadmap.py --write`.",
             f"기준일: {data['as_of']} · [상태 대시보드](DEVELOPMENT_STATUS.md) · [P0~P10 이력](ROADMAP.md)",
             "", "설계가 곧 구현 완료는 아니다. 선행 대기와 물리/외부 차단을 구분하며 증거가 없으면 완료하지 않는다.",
             "`▶`는 실제 진행중 항목에만 붙인다. 다음 우선 항목은 대시보드에서 확인한다.",
             "", "[소스·GUI-UP 감사](FRAMEWORK_EXPANSION_AUDIT.md) · [Native IDE/Designer 설계](IDE_DESIGNER_ARCHITECTURE.md)"]
    for phase, title in data["phases"].items():
        lines.extend(["", f"## {phase} — {title}", "",
                      "| ID | 현재 상태 | 상세 상태/차단 조건 | 범위 | 선행 작업 | 완료 기준 | 테스트 | 증거 |",
                      "|---|---|---|---|---|---|---|---|"])
        for task in [t for t in data["tasks"] if t["phase"] == phase]:
            detail = task["status_detail"]
            if waiting := unmet(task, by_id):
                detail += " 미완료 선행: " + ", ".join(waiting) + "."
            if task["blocked_conditions"]:
                detail += " 환경/차단: " + task["blocked_conditions"]
            cells = [f"**{task['id']}** {task['title']}", badge(task, by_id, data["active_task"]),
                     detail, task["scope"], ", ".join(task["prerequisites"]) or "없음", task["acceptance"],
                     task["tests"], evidence_links(task)]
            lines.append("| " + " | ".join(escape(cell) for cell in cells) + " |")
    lines.extend(["", "## 요구사항 및 기존 작업 연결", "", "| 요구사항 | 실행 작업 |", "|---|---|"])
    for source, targets in data["upstream"].items():
        lines.append(f"| {source} | {', '.join(targets)} |")
    lines.extend(["", "| 기존 ID | 기존 상태 | 신규 실행/검증 작업 |", "|---|---|---|"])
    for source, targets in data["legacy_links"].items():
        lines.append(f"| {source} | {STATES[by_id[source]['status']]} | {', '.join(targets)} |")
    return "\n".join(lines) + "\n"


def summary_counts(tasks):
    counts = Counter(t["status"] for t in tasks)
    return [counts[key] for key in STATES]


def dashboard(data, by_id):
    span = phase_range_label(data)
    lines = ["# GraphicsUI 개발 진행 대시보드", "",
             f"**자동 생성:** [상태 정본](DEVELOPMENT_TASKS.json). 역사적 범위는 [P0~P10 상세](ROADMAP_STATUS.md), 신규 실행은 [{span}](EXTENSION_ROADMAP.md).",
             f"기준일: {data['as_of']}", "", "## 현재 작업", "",
             f"- 실제 실행: **{data['active_task'] or '없음'}**",
             f"- 다음 우선: **{data['focus'] or '없음'}**" +
             (f" {by_id[data['focus']]['title']} — {badge(by_id[data['focus']], by_id, data['active_task'])}" if data['focus'] else ""),
             "- 선행 충족은 환경/권한/실기 준비와 별개다. 완료는 해당 ID 범위의 검증을 뜻한다.",
             "", "| 범위 | 전체 | 완료 | 진행중 | 미진행 | 차단 | QA 대기 | 완료율 |",
             "|---|---:|---:|---:|---:|---:|---:|---:|"]
    for title, tasks in [("기존 P0~P10", data["legacy"]), (f"신규 {span}", data["tasks"]),
                         ("전체", data["legacy"] + data["tasks"])] + [
                         (phase, [t for t in data["tasks"] if t["phase"] == phase]) for phase in data["phases"]]:
        counts = summary_counts(tasks)
        lines.append(f"| {title} | {len(tasks)} | " + " | ".join(map(str, counts)) +
                     f" | {counts[0] / len(tasks):.1%} |")
    lines.extend(["", "## 선행 충족, 착수 후보", "", "| ID | 내용 | 환경 조건 |", "|---|---|---|"])
    for task in ready_tasks(data, by_id):
        lines.append(f"| {task['id']} | {escape(task['title'])} | {escape(task['blocked_conditions'] or '실행 시 확인')} |")
    lines.extend(["", "## 차단·QA 대기", "", "| ID | 상태 | 이유 / 필요한 증거 |", "|---|---|---|"])
    for task in data["tasks"]:
        if task["status"] in ("blocked", "qa_pending"):
            lines.append(f"| {task['id']} | {STATES[task['status']]} | {escape(task['blocked_conditions'])} |")
    lines.extend(["", "## 기존 미완료 작업", "", "| ID | 상태 | 상세 이력 | 신규 실행 링크 |", "|---|---|---|---|"])
    for task in data["legacy"]:
        if task["status"] != "done":
            bridge = ", ".join(data["legacy_links"].get(task["id"], [])) or "기존 연구 조건 유지"
            lines.append(f"| {task['id']} | {STATES[task['status']]} | [기존 작업별 상태](ROADMAP_STATUS.md) | {bridge} |")
    return "\n".join(lines) + "\n"


def project_legacy(data, original):
    status = {t["id"]: LEGACY_LABELS[t["status"]] for t in data["legacy"]}
    if set(legacy_rows(original)) != set(status):
        raise ValueError("legacy registry IDs do not match roadmap")
    return LEGACY_ROW.sub(lambda m: f"| {m[1]} | {status[m[1]]} | {m[3]}", original)


def project_legacy_summary(data, original):
    counts = Counter(LEGACY_LABELS[t["status"]] for t in data["legacy"])
    replacement = f"기존 105개 작업은 **완료{counts['완료']} · 진행중{counts['진행중']} · 미진행{counts['미진행']}**이다."
    rendered, count = re.subn(r"기존 105개 작업은 \*\*완료\d+ · 진행중\d+ · 미진행\d+\*\*이다\.", replacement, original)
    if count != 1:
        raise ValueError("legacy status summary marker missing or duplicated")
    return rendered


def documents(data, by_id):
    return {DOCS / "EXTENSION_ROADMAP.md": expansion(data, by_id),
            DOCS / "DEVELOPMENT_STATUS.md": dashboard(data, by_id),
            DOCS / "ROADMAP.md": project_legacy(data, (DOCS / "ROADMAP.md").read_text(encoding="utf-8")),
            DOCS / "ROADMAP_STATUS.md": project_legacy_summary(data, (DOCS / "ROADMAP_STATUS.md").read_text(encoding="utf-8"))}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group(required=True)
    for mode in ("--write", "--check", "--next", "--status"):
        modes.add_argument(mode, action="store_true")
    args = parser.parse_args()
    try:
        data = load_registry()
        by_id = validate(data)
        for task in data["tasks"]:
            for path in task["evidence"]:
                if not (DOCS / path).is_file():
                    raise ValueError(f"{task['id']}: missing evidence file {path}")
        if args.next:
            if data["active_task"]:
                task = by_id[data["active_task"]]
                print(f"{task['id']}: {task['title']} (실제 진행중)")
            else:
                eligible = ready_tasks(data, by_id)
                focus = data["focus"]
                for task in sorted(eligible, key=lambda t: (t["id"] != focus, t["id"])):
                    print(f"{task['id']}: {task['title']}")
            return 0
        if args.status:
            print(dashboard(data, by_id))
            return 0
        drift = []
        for path, content in documents(data, by_id).items():
            existing = path.read_text(encoding="utf-8") if path.exists() else None
            if existing != content:
                if args.write:
                    path.write_text(content, encoding="utf-8", newline="\n")
                else:
                    drift.append(path.name)
        if drift:
            raise ValueError("generated document drift: " + ", ".join(drift))
        print(f"registry valid: {len(data['legacy'])} legacy + {len(data['tasks'])} expansion tasks")
        return 0
    except (ValueError, KeyError, TypeError, OSError) as error:
        print(f"roadmap: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
