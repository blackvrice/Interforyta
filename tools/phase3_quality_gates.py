"""Summarize registered quality criteria without promoting prototype evidence to product acceptance."""

GATES = ("Architecture", "Product", "Performance", "Developer Experience")
STATES = ("FAIL", "BLOCKED", "NOT TESTED", "PASS")


def verdict(states):
    values = set(states)
    if not values:
        return "NOT TESTED"
    if values - set(STATES):
        raise ValueError("Unknown quality gate status")
    return next(state for state in STATES if state in values)


def evaluate(checklist, checks):
    if checklist["case_id"] != "p3-quality-gates-v1" or set(checklist["gates"]) != set(GATES):
        raise ValueError("Unknown quality gate registration")
    gates = {}
    for gate in GATES:
        spec = checklist["gates"][gate]
        criteria = spec["criteria"]
        if not criteria or len({row["id"] for row in criteria}) != len(criteria) or not spec["integration_pending"]:
            raise ValueError(f"Incomplete quality gate registration: {gate}")
        rows = []
        for row in criteria:
            statuses = [checks[name]["status"] for name in row["checks"]]
            rows.append(dict(**row, implementation=verdict(statuses)))
        design = verdict(row["design"] for row in rows)
        probe_verdict = verdict(row["implementation"] for row in rows)
        product = verdict((probe_verdict, checklist["integrated_product_evidence"]))
        gates[gate] = dict(design=design, prototype_implementation=probe_verdict, integrated_implementation=product,
                           adoption=verdict((design, product)), integration_pending=spec["integration_pending"], criteria=rows)
    return dict(gates=gates, quality_prerequisite=verdict(gate["adoption"] for gate in gates.values()))
