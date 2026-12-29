#!/usr/bin/env python3
"""Generate ResolveGameAddresses() from pattern .bin files."""

import argparse
from pathlib import Path


def parse_ids(paths: list[Path]) -> list[int]:
    ids: set[int] = set()
    for path in paths:
        for raw in path.read_text(encoding="utf-8", errors="ignore").splitlines():
            line = raw.strip()
            if not line or line.startswith("#") or line.startswith("//") or "," not in line:
                continue
            key, val = (p.strip() for p in line.split(",", 1))
            if key.lower() == "id":
                try:
                    ids.add(int(val, 16) if val.lower().startswith("0x") else int(val, 10))
                except ValueError:
                    pass
    return sorted(ids)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", required=True, help="Output C++ file")
    parser.add_argument("--patterns", nargs="+", required=True, help="Pattern .bin files")
    args = parser.parse_args()

    ids = parse_ids([Path(p) for p in args.patterns])
    lines = [
        "// AUTO-GENERATED FILE - DO NOT EDIT",
        "#include <memory/GameAddress.hh>",
        "#include <memory/RuntimePattern.hh>",
        "",
        "void",
        "ResolveGameAddresses (const Rainbomizer::RuntimePatternManager &manager)",
        "{",
    ]
    for pat_id in ids:
        lines.append(
            f"    GameAddress<{pat_id}>::SetResolvedAddress (manager.GetResolvedAddress ({pat_id}));"
        )
        lines.append(
            f"    GameAddress<{pat_id}>::SetOptional (manager.IsOptional ({pat_id}));"
        )
    lines.append("}")
    lines.append("")

    content = "\n".join(lines)
    out = Path(args.output)
    out.parent.mkdir(parents=True, exist_ok=True)
    if not out.exists() or out.read_text(encoding="utf-8") != content:
        out.write_text(content, encoding="utf-8")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
