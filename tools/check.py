#!/usr/bin/env python3
"""NIC-Agni's check: the links hold, the lines are short, the sums are current.

Run from the repository's root: python3 tools/check.py
"""

import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LINK = re.compile(r"\[[^\]]*\]\(([^)\s]+)\)")


def anchors(path):
    """The #anchors a Markdown file's headings give, as GitHub makes them."""
    out = set()
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = re.match(r"^#{1,6}\s+(.*)$", line)
            if not m:
                continue
            text = re.sub(r"[*`]", "", m.group(1)).strip().lower()
            text = re.sub(r"[^\w\- ]", "", text, flags=re.UNICODE)
            out.add(text.replace(" ", "-"))
    return out


def markdown_files():
    for base, dirs, files in os.walk(ROOT):
        dirs[:] = [d for d in dirs if not d.startswith(".") and d != "__pycache__"]
        for name in files:
            if name.endswith(".md"):
                yield os.path.join(base, name)


def main():
    errors = []
    for path in markdown_files():
        rel = os.path.relpath(path, ROOT)
        with open(path, encoding="utf-8") as f:
            lines = f.read().split("\n")
        for n, line in enumerate(lines, 1):
            if len(line) > 100 and not line.startswith("|") and "](" not in line \
                    and "<img" not in line:
                errors.append(f"{rel}:{n}: line of {len(line)} characters")
            for target in LINK.findall(line):
                if re.match(r"^[a-z]+:", target):
                    continue
                file_part, _, anchor = target.partition("#")
                dest = os.path.normpath(os.path.join(os.path.dirname(path), file_part)) \
                    if file_part else path
                if not os.path.exists(dest):
                    errors.append(f"{rel}:{n}: no such file: {target}")
                elif anchor and dest.endswith(".md") and anchor not in anchors(dest):
                    errors.append(f"{rel}:{n}: no such anchor: {target}")

    numbers = os.path.join(ROOT, "calc", "out", "numbers.md")
    before = open(numbers, encoding="utf-8").read() if os.path.exists(numbers) else ""
    subprocess.run([sys.executable, "-I", os.path.join("calc", "budget.py")], cwd=ROOT,
                   check=True, stdout=subprocess.DEVNULL)
    after = open(numbers, encoding="utf-8").read()
    if before != after:
        errors.append("calc/out/numbers.md was not current; it is written anew — commit it")

    for e in errors:
        print(e)
    print("check: " + ("OK" if not errors else f"{len(errors)} problem(s)"))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
