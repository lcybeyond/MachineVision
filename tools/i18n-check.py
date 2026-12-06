#!/usr/bin/env python3
"""Fail when a literal Language.text/status/auditText() string has no English
entry in the translations dictionary of ui/qml/Language.qml.

Only literal arguments are checked: calls built from variables or concatenation
cannot be verified statically and are reported as skipped counts, not failures.

Usage: i18n-check.py [repository-root]
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

CALL_RE = re.compile(r'Language\.(?:text|status|auditText)\(\s*"((?:[^"\\]|\\.)*)"')
ENTRY_RE = re.compile(r'"((?:[^"\\]|\\.)*)"\s*:')
DICT_RE = re.compile(r"property var translations:\s*\(\{(.*?)\n    \}\)", re.S)


def main() -> int:
    root = Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
    language_file = root / "ui" / "qml" / "Language.qml"
    if not language_file.is_file():
        print(f"i18n-check: cannot find {language_file}", file=sys.stderr)
        return 2

    source = language_file.read_text(encoding="utf-8")
    match = DICT_RE.search(source)
    if not match:
        print("i18n-check: translations dictionary not found", file=sys.stderr)
        return 2
    entries = ENTRY_RE.findall(match.group(1))
    known = set(entries)

    # 重复 key 会让后面的值静默覆盖前面的值（曾导致"删除"显示成 Removed）
    duplicates = sorted({key for key in entries if entries.count(key) > 1})

    used: dict[str, Path] = {}
    for qml_file in sorted((root / "ui" / "qml").rglob("*.qml")):
        for literal in CALL_RE.findall(qml_file.read_text(encoding="utf-8")):
            used.setdefault(literal, qml_file)

    if duplicates:
        print(f"i18n-check: {len(duplicates)} duplicate key(s) in translations "
              "(later value silently overrides the earlier one):")
        for key in duplicates:
            print(f"  {key!r}")
        return 1

    missing = {literal: path for literal, path in used.items() if literal not in known}
    if missing:
        print(f"i18n-check: {len(missing)} literal string(s) have no English translation:")
        for literal, path in sorted(missing.items()):
            print(f"  {path.relative_to(root)}: {literal!r}")
        print("Add them to ui/qml/Language.qml -> translations.")
        return 1

    print(f"i18n-check: {len(used)} literal strings, all translated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
