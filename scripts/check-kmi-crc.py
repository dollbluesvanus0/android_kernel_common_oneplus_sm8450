#!/usr/bin/env python3
"""Compare two Linux kernel Module.symvers files for KMI/ABI CRC regressions.

Exit codes:
  0: No baseline provided/found (emits non-fatal warning), or no symbol was
     removed and no CRC changed relative to the baseline.
  1: Baseline exists and at least one symbol was removed or had its CRC changed.
  2: Invalid invocation or unreadable/malformed current Module.symvers.
"""

from __future__ import annotations

import argparse
import pathlib
import sys
from typing import Dict, List, Optional, Set, Tuple

SymEntry = Tuple[str, str, str, str]  # (crc, module, export_type, namespace)


def parse_symvers(path: pathlib.Path) -> Dict[str, SymEntry]:
    symbols: Dict[str, SymEntry] = {}
    with path.open("r", encoding="utf-8", errors="strict") as fh:
        for lineno, raw in enumerate(fh, start=1):
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split("\t")
            if len(parts) < 4:
                parts = line.split()
            if len(parts) < 4:
                raise ValueError(f"{path}:{lineno}: expected >= 4 columns, got {len(parts)}")
            crc = parts[0].lower()
            if not crc.startswith("0x"):
                raise ValueError(f"{path}:{lineno}: invalid CRC token {parts[0]!r}")
            name = parts[1]
            module = parts[2]
            export_type = parts[3]
            namespace = parts[4] if len(parts) >= 5 else ""
            symbols[name] = (crc, module, export_type, namespace)
    return symbols


def parse_symbol_lists(paths: List[pathlib.Path]) -> Set[str]:
    allowlist: Set[str] = set()
    for path in paths:
        if not path.is_file():
            print(f"WARNING: symbol list not found, skipping: {path}", file=sys.stderr)
            continue
        with path.open("r", encoding="utf-8", errors="replace") as fh:
            for raw in fh:
                line = raw.strip()
                if not line or line.startswith("#") or line.startswith("["):
                    continue
                allowlist.add(line.split()[0])
    return allowlist


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description="Diff kernel Module.symvers CRCs against a KMI baseline."
    )
    parser.add_argument(
        "--baseline",
        default="",
        help="Path to baseline Module.symvers (optional; warns and exits 0 if absent).",
    )
    parser.add_argument(
        "--current",
        required=True,
        help="Path to newly built Module.symvers.",
    )
    parser.add_argument(
        "--symbol-list",
        action="append",
        default=[],
        help="Optional GKI ABI symbol list file (repeatable) used to tag critical hits.",
    )
    parser.add_argument(
        "--max-display",
        type=int,
        default=50,
        help="Maximum entries to print per diff category (default: 50).",
    )
    args = parser.parse_args(argv)

    current_path = pathlib.Path(args.current)
    if not current_path.is_file():
        print(f"ERROR: current Module.symvers not found: {current_path}", file=sys.stderr)
        return 2

    if not args.baseline:
        print(
            "WARNING: No baseline Module.symvers configured; skipping KMI CRC diff "
            "(upload kernel-diagnostics from a known-good build to establish a baseline)."
        )
        return 0

    baseline_path = pathlib.Path(args.baseline)
    if not baseline_path.is_file():
        print(
            f"WARNING: Baseline Module.symvers not found at '{baseline_path}'; "
            "skipping KMI CRC diff."
        )
        return 0

    try:
        baseline = parse_symvers(baseline_path)
        current = parse_symvers(current_path)
    except (OSError, UnicodeDecodeError, ValueError) as exc:
        print(f"ERROR: failed to parse Module.symvers: {exc}", file=sys.stderr)
        return 2

    vendor_syms = parse_symbol_lists([pathlib.Path(p) for p in args.symbol_list])

    removed = sorted(set(baseline) - set(current))
    added = sorted(set(current) - set(baseline))
    changed = sorted(
        sym for sym in set(baseline) & set(current) if baseline[sym][0] != current[sym][0]
    )
    unchanged = len(baseline) - len(removed) - len(changed)

    print(
        f"KMI CRC check: baseline={len(baseline)} current={len(current)} "
        f"unchanged={unchanged} changed={len(changed)} removed={len(removed)} added={len(added)}"
    )

    if vendor_syms:
        vendor_removed = [s for s in removed if s in vendor_syms]
        vendor_changed = [s for s in changed if s in vendor_syms]
        print(
            f"Vendor symbol list hits ({len(vendor_syms)} tracked): "
            f"changed={len(vendor_changed)} removed={len(vendor_removed)}"
        )

    def tag(sym: str) -> str:
        return " [VENDOR-KMI]" if sym in vendor_syms else ""

    if changed:
        print(f"\nCRC CHANGED ({len(changed)}):")
        for sym in changed[: args.max_display]:
            old_crc, old_mod, _, _ = baseline[sym]
            new_crc, new_mod, _, _ = current[sym]
            print(f"  {sym}{tag(sym)}: {old_crc} ({old_mod}) -> {new_crc} ({new_mod})")
        if len(changed) > args.max_display:
            print(f"  ... ({len(changed) - args.max_display} more omitted)")

    if removed:
        print(f"\nREMOVED ({len(removed)}):")
        for sym in removed[: args.max_display]:
            old_crc, old_mod, old_exp, _ = baseline[sym]
            print(f"  {sym}{tag(sym)}: {old_crc} ({old_mod}, {old_exp})")
        if len(removed) > args.max_display:
            print(f"  ... ({len(removed) - args.max_display} more omitted)")

    if added:
        print(f"\nADDED ({len(added)}):")
        for sym in added[: min(args.max_display, 20)]:
            new_crc, new_mod, new_exp, _ = current[sym]
            print(f"  {sym}{tag(sym)}: {new_crc} ({new_mod}, {new_exp})")
        if len(added) > min(args.max_display, 20):
            print(f"  ... ({len(added) - min(args.max_display, 20)} more omitted)")

    if changed or removed:
        print(
            "\nERROR: KMI/ABI regression detected (CRC changed or symbol removed).",
            file=sys.stderr,
        )
        return 1

    print("PASS: No KMI symbol removals or CRC changes detected.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
