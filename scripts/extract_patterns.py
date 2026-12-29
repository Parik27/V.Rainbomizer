#!/usr/bin/env python3
"""Extract .pat_ids entries from object files and annotate pattern files with used_by."""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
from collections import defaultdict
from pathlib import Path


def get_patterns_from_obj(obj_file: str) -> list[int]:
    if shutil.which("llvm-objdump"):
        cmd = ["llvm-objdump", "-s", "-j", ".pat_ids", obj_file]
        tool = "objdump"
    elif shutil.which("objdump"):
        cmd = ["objdump", "-s", "-j", ".pat_ids", obj_file]
        tool = "objdump"
    elif shutil.which("dumpbin"):
        cmd = ["dumpbin", "/RAWDATA", "/SECTION:.pat_ids$m", obj_file]
        tool = "dumpbin"
    else:
        print(f"Extraction tool not found for {obj_file}", file=sys.stderr)
        return []

    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        return []

    raw_hex = ""
    for line in result.stdout.splitlines():
        if tool == "objdump":
            match = re.match(r"\s*[0-9a-fA-F]+\s+(([0-9a-fA-F]{8}\s*)+)", line)
        else:
            match = re.match(r"\s*[0-9a-fA-F]+:\s+(([0-9a-fA-F]{2}\s*)+)", line)
        if match:
            raw_hex += match.group(1).replace(" ", "")

    found_ids: set[int] = set()
    for i in range(0, len(raw_hex), 8):
        chunk = raw_hex[i : i + 8]
        if len(chunk) == 8:
            val = struct.unpack("<I", bytes.fromhex(chunk))[0]
            if val != 0:
                found_ids.add(val)

    return sorted(found_ids)


def normalize_tu_name(obj_file: str) -> str:
    name = os.path.basename(obj_file)
    for suffix in (".obj", ".o"):
        if name.endswith(suffix):
            name = name[: -len(suffix)]
    return name


def annotate_pattern_file(path: Path, id_to_tus: dict[int, list[str]]) -> int:
    raw = path.read_bytes()
    eol = "\r\n" if b"\r\n" in raw else "\n"
    lines = raw.decode("utf-8", errors="ignore").splitlines()

    out: list[str] = []
    seen_ids: set[int] = set()
    cur_id: int | None = None
    last_directive_idx: int | None = None
    annotated_count = 0

    def flush_used_by() -> None:
        nonlocal annotated_count
        if cur_id is None or cur_id in seen_ids or last_directive_idx is None:
            return
        seen_ids.add(cur_id)
        tus = id_to_tus.get(cur_id)
        if tus:
            out.insert(last_directive_idx + 1, f"used_by, {', '.join(tus)}")
            annotated_count += 1

    for line in lines:
        stripped = line.strip()
        if not stripped or stripped.startswith("#") or stripped.startswith("//"):
            out.append(line)
            continue

        key = stripped.split(",", 1)[0].strip().lower()
        if key == "used_by":
            continue

        if key == "id":
            flush_used_by()
            cur_id = None
            last_directive_idx = None
            if "," in stripped:
                val = stripped.split(",", 1)[1].strip()
                try:
                    cur_id = int(val, 16) if val.lower().startswith("0x") else int(val, 10)
                except ValueError:
                    cur_id = None
            out.append(line)
            last_directive_idx = len(out) - 1
            continue

        out.append(line)
        if cur_id is not None:
            last_directive_idx = len(out) - 1

    flush_used_by()
    path.write_bytes((eol.join(out) + eol).encode("utf-8"))
    return annotated_count


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--patterns", nargs="+", required=True, help="Pattern files to annotate")
    parser.add_argument("--objs", nargs="+", required=True, help="Object files (or semicolon-separated list)")
    args = parser.parse_args()

    obj_files: list[str] = []
    for item in args.objs:
        obj_files.extend(p for p in item.split(";") if p)

    id_to_tus_set: dict[int, set[str]] = defaultdict(set)
    for obj in obj_files:
        tu = normalize_tu_name(obj)
        for pat_id in get_patterns_from_obj(obj):
            id_to_tus_set[pat_id].add(tu)

    id_to_tus = {pat_id: sorted(tus) for pat_id, tus in id_to_tus_set.items()}
    print(f"Extracted {len(id_to_tus)} pattern IDs across {len(obj_files)} object files.")

    for pat_file in args.patterns:
        p = Path(pat_file)
        count = annotate_pattern_file(p, id_to_tus)
        print(f"Updated {p}: annotated {count} pattern entries.")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
