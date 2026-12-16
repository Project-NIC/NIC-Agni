"""The settings' bytes in core/settings.h against FRAMES.md's table.

Run: python3 tests/check_layout.py [path to FRAMES.md]
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent


def main():
    frames = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent / "FRAMES.md"
    text = frames.read_text(encoding="utf-8")
    table = text.split("## The settings", 1)[1].split("\n## ", 1)[0]
    rows = [m.group(1) for m in re.finditer(r"^\| (\d+(?:–\d+)?) \|", table, re.M)]
    starts = [int(r.split("–")[0]) for r in rows]
    end = int(rows[-1].split("–")[-1]) + 1
    size = int(re.search(r"(\d+) B;", table).group(1))

    header = (HERE / "core" / "settings.h").read_text(encoding="utf-8")
    enum = header.split("enum settings_byte", 1)[1].split("};", 1)[0]
    offsets = [int(v) for v in re.findall(r"S_\w+ = (\d+)", enum)]
    c_size = int(re.search(r"#define SETTINGS_SIZE (\d+)u", header).group(1))

    bad = []
    if offsets != starts:
        bad.append(f"the bytes differ: settings.h {offsets}, FRAMES.md {starts}")
    if not c_size == size == end:
        bad.append(f"the size differs: settings.h {c_size}, FRAMES.md {size} and {end}")
    for b in bad:
        print("check_layout:", b)
    print("check_layout:", "OK" if not bad else "FAILED")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
