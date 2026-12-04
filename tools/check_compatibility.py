#!/usr/bin/env python3
# Copyright (c) 2026 ps5-emulator contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate docs/compatibility/compatibility.json against schema v1.

Run from the repository root (or anywhere — paths resolve relative to this
file). Exits non-zero on any violation so CI can gate on it.
"""
import json
import re
import sys
from pathlib import Path

DATE_RE = re.compile(r"^\d{4}-\d{2}-\d{2}$")
URL_RE = re.compile(r"^https?://")

REQUIRED_TOP = {
    "schema_version",
    "emulator",
    "emulator_version",
    "updated",
    "status_vocabulary",
    "titles",
}


def fail(errors: list, message: str) -> None:
    errors.append(message)


def check_title(entry: object, index: int, vocabulary: set, errors: list) -> None:
    where = f"titles[{index}]"
    if not isinstance(entry, dict):
        fail(errors, f"{where}: not an object")
        return

    for field in ("name", "developer", "this_project", "public_landscape"):
        if field not in entry:
            fail(errors, f"{where}: missing required field '{field}'")

    name = entry.get("name")
    if not isinstance(name, str) or not name.strip():
        fail(errors, f"{where}: 'name' must be a non-empty string")

    title_id = entry.get("title_id")
    if title_id is not None and not isinstance(title_id, str):
        fail(errors, f"{where}: 'title_id' must be a string or null")

    # this_project block
    tp = entry.get("this_project")
    if isinstance(tp, dict):
        status = tp.get("status")
        if status not in vocabulary:
            fail(errors, f"{where}: this_project.status '{status}' not in vocabulary")
        if not isinstance(tp.get("details"), str) or not tp["details"].strip():
            fail(errors, f"{where}: this_project.details must be a non-empty string")
        if "tested_on" not in tp:
            fail(errors, f"{where}: this_project.tested_on missing (use null)")
    else:
        fail(errors, f"{where}: 'this_project' must be an object")

    # public_landscape block
    pl = entry.get("public_landscape")
    if isinstance(pl, dict):
        as_of = pl.get("as_of")
        if not isinstance(as_of, str) or not DATE_RE.match(as_of):
            fail(errors, f"{where}: public_landscape.as_of must be YYYY-MM-DD")
        best = pl.get("best_reported")
        if isinstance(best, dict):
            for field in ("project", "stage", "source"):
                value = best.get(field)
                if not isinstance(value, str) or not value.strip():
                    fail(errors, f"{where}: best_reported.{field} must be a non-empty string")
            source = best.get("source")
            if isinstance(source, str) and source.strip() and not URL_RE.match(source):
                fail(errors, f"{where}: best_reported.source must be an http(s) URL")
        else:
            fail(errors, f"{where}: best_reported must be an object")
        if "other_platforms" not in pl:
            fail(errors, f"{where}: other_platforms missing (use null)")
    else:
        fail(errors, f"{where}: 'public_landscape' must be an object")


def main() -> int:
    path = Path(__file__).resolve().parent.parent / "docs" / "compatibility" / "compatibility.json"
    errors: list[str] = []

    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        print(f"FAIL: cannot load {path}: {exc}")
        return 1

    for field in REQUIRED_TOP:
        if field not in data:
            fail(errors, f"missing required top-level field '{field}'")

    if data.get("schema_version") != 1:
        fail(errors, "schema_version must be 1")

    updated = data.get("updated")
    if not isinstance(updated, str) or not DATE_RE.match(updated):
        fail(errors, "updated must be YYYY-MM-DD")

    vocabulary = data.get("status_vocabulary")
    if not isinstance(vocabulary, list) or not vocabulary:
        fail(errors, "status_vocabulary must be a non-empty list")
        vocabulary = []
    vocab_set = set(vocabulary)

    titles = data.get("titles")
    if not isinstance(titles, list) or not titles:
        fail(errors, "titles must be a non-empty list")
        titles = []

    seen_names = set()
    for index, entry in enumerate(titles):
        check_title(entry, index, vocab_set, errors)
        if isinstance(entry, dict):
            name = entry.get("name")
            if isinstance(name, str):
                if name in seen_names:
                    fail(errors, f"titles[{index}]: duplicate name '{name}'")
                seen_names.add(name)

    if errors:
        print(f"FAIL: {len(errors)} problem(s) in {path.relative_to(path.parent.parent.parent)}:")
        for message in errors:
            print(f"  - {message}")
        return 1

    print(
        f"OK: compatibility database valid — {len(titles)} title(s), "
        f"schema v{data['schema_version']}, updated {updated}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())