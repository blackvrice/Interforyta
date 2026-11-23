"""Rank possible formatting sites from an observed label and the supplied working source."""

import json
from pathlib import PurePosixPath
import re
import sys


LITERALS = re.compile(r'"(?:\\[\s\S]|[^"\\])*"')
PREFIX = re.compile(r"[A-Za-z][A-Za-z0-9 ]{0,30}: ")
MANUAL = {".cpp", ".hpp", ".qml", ".slint", ".rml"}


def candidates(request):
    if set(request) != {"actual", "expected", "model", "files", "order"}:
        raise ValueError("Unexpected diagnostic inputs")
    actual, expected, model = (request[k] for k in ("actual", "expected", "model"))
    if not model or not actual.endswith(model) or not expected.endswith(model) or actual == expected:
        raise ValueError("Only label decoration mismatches are supported")
    wrong, wanted = actual[:-len(model)], expected[:-len(model)]
    if not PREFIX.fullmatch(wrong) or not PREFIX.fullmatch(wanted):
        raise ValueError("Unsupported text decoration")
    if request["order"] not in ("ascending", "descending"):
        raise ValueError("Unsupported candidate order")
    options = []
    for name, content in request["files"].items():
        path = PurePosixPath(name)
        if path.is_absolute() or len(path.parts) != 1 or path.suffix not in MANUAL or "\\" in name or ":" in name:
            raise ValueError("Invalid diagnostic source name")
        for span in LITERALS.finditer(content):
            literal = span.group()[1:-1]
            if not literal.startswith(wrong):
                continue
            options.append(dict(file=name, offset=span.start() + 1, before=wrong, after=wanted))
    options.sort(key=lambda item: (item["file"].casefold(), item["offset"]), reverse=request["order"] == "descending")
    if not 1 <= len(options) <= 32:
        raise ValueError("Diagnostic evidence has no bounded candidate set")
    return options


if __name__ == "__main__":
    json.dump({"candidates": candidates(json.load(sys.stdin))}, sys.stdout, ensure_ascii=True)
    sys.stdout.write("\n")
