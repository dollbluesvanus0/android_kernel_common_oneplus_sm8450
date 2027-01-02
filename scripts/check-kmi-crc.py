#!/usr/bin/env python3
"""Compare two Linux kernel Module.symvers files for KMI/ABI CRC regressions.

Supports both plain-text and gzip-compressed (.gz) Module.symvers files as well
as compact 2-column CRC TSV baselines (0x<crc>\t<symbol>).

Exit codes:
  0: No baseline provided/found (emits non-fatal warning unless --strict), or
     no symbol was removed and no CRC changed relative to the baseline, or
     --write-baseline succeeded.
  1: Baseline exists and at least one checked symbol was removed or had its
     CRC changed.
  2: Invalid invocation, missing baseline under --strict, or unreadable/
     malformed Module.symvers.
"""

from __future__ import annotations

import argparse
import gzip
import pathlib
import sys
from typing import Dict, List, Optional, Set, TextIO, Tuple

SymEntry = Tuple[str, str, str, str]  # (crc, module, export_type, namespace)


def _open_text_maybe_gzip(path: pathlib.Path) -> TextIO:
    with path.open("rb") as probe:
        magic = probe.read(2)
    if magic == b"\x1f\x8b" or path.suffix.lower() == ".gz":
        return gzip.open(path, "rt", encoding="utf-8", errors="strict")
    return path.open("r", encoding="utf-8", errors="strict")


def parse_symvers(path: pathlib.Path) -> Dict[str, SymEntry]:
    symbols: Dict[str, SymEntry] = {}
    with _open_text_maybe_gzip(path) as fh:
        for lineno, raw in enumerate(fh, start=1):
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split("\t")
            if len(parts) < 2:
                parts = line.split()
            if len(parts) < 2:
                raise ValueError(f"{path}:{lineno}: expected >= 2 columns, got {len(parts)}")
            crc = parts[0].lower()
            if not crc.startswith("0x"):
                raise ValueError(f"{path}:{lineno}: invalid CRC token {parts[0]!r}")
            name = parts[1]
            if len(parts) >= 4:
                module = parts[2]
                export_type = parts[3]
                namespace = parts[4] if len(parts) >= 5 else ""
            elif len(parts) == 2:
                module = "vmlinux"
                export_type = "EXPORT_SYMBOL"
                namespace = ""
            else:
                raise ValueError(f"{path}:{lineno}: expected 2 or >= 4 columns, got {len(parts)}")
            symbols[name] = (crc, module, export_type, namespace)
    return symbols


def write_baseline(symbols: Dict[str, SymEntry], out_path: pathlib.Path) -> None:
    lines: List[str] = []
    for name in sorted(symbols):
        crc, module, export_type, namespace = symbols[name]
        if namespace:
            lines.append(f"{crc}\t{name}\t{module}\t{export_type}\t{namespace}\n")
        else:
            lines.append(f"{crc}\t{name}\t{module}\t{export_type}\n")
    payload = "".join(lines).encode("utf-8")
    out_path.parent.mkdir(parents=True, exist_ok=True)
    if out_path.suffix.lower() == ".gz":
        with out_path.open("wb") as raw_fh:
            with gzip.GzipFile(filename="", mode="wb", fileobj=raw_fh, mtime=0) as gz_fh:
                gz_fh.write(payload)
    else:
        out_path.write_bytes(payload)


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
        help="Path to baseline Module.symvers (plain or .gz; optional unless --strict).",
    )
    parser.add_argument(
        "--current",
        required=True,
        help="Path to newly built Module.symvers (plain or .gz).",
    )
    parser.add_argument(
        "--symbol-list",
        action="append",
        default=[],
        help="Optional GKI ABI symbol list file (repeatable) used to tag critical hits.",
    )
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Fail with exit code 2 if --baseline is unset or the file does not exist.",
    )
    parser.add_argument(
        "--vendor-only",
        action="store_true",
        help="Only fail on removed/changed symbols present in --symbol-list (still reports all).",
    )
    parser.add_argument(
        "--ignore-prefix",
        action="append",
        default=[],
        help="Ignore removed/changed symbols starting with this prefix (repeatable).",
    )
    parser.add_argument(
        "--write-baseline",
        default="",
        help="Write a normalized deterministic baseline (plain or .gz) from --current and exit.",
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

    if args.write_baseline:
        try:
            current = parse_symvers(current_path)
            out_path = pathlib.Path(args.write_baseline)
            write_baseline(current, out_path)
        except (OSError, UnicodeDecodeError, ValueError) as exc:
            print(f"ERROR: failed to write baseline: {exc}", file=sys.stderr)
            return 2
        print(f"Wrote {len(current)} KMI symbols to {out_path} ({out_path.stat().st_size} bytes).")
        return 0

    if not args.baseline:
        msg = (
            "No baseline Module.symvers configured; skipping KMI CRC diff "
            "(commit android/kmi_baseline_symvers.gz or pass baseline_symvers_url)."
        )
        if args.strict:
            print(f"ERROR: {msg}", file=sys.stderr)
            return 2
        print(f"WARNING: {msg}")
        return 0

    baseline_path = pathlib.Path(args.baseline)
    if not baseline_path.is_file():
        msg = f"Baseline Module.symvers not found at '{baseline_path}'"
        if args.strict:
            print(f"ERROR: {msg}.", file=sys.stderr)
            return 2
        print(f"WARNING: {msg}; skipping KMI CRC diff.")
        return 0

    try:
        baseline = parse_symvers(baseline_path)
        current = parse_symvers(current_path)
    except (OSError, UnicodeDecodeError, ValueError) as exc:
        print(f"ERROR: failed to parse Module.symvers: {exc}", file=sys.stderr)
        return 2

    if not baseline:
        print(f"ERROR: baseline Module.symvers is empty: {baseline_path}", file=sys.stderr)
        return 2
    if not current:
        print(f"ERROR: current Module.symvers is empty: {current_path}", file=sys.stderr)
        return 2

    vendor_syms = parse_symbol_lists([pathlib.Path(p) for p in args.symbol_list])
    ignore_prefixes = tuple(p for p in args.ignore_prefix if p)

    def is_ignored(sym: str) -> bool:
        return bool(ignore_prefixes) and sym.startswith(ignore_prefixes)

    removed_all = sorted(set(baseline) - set(current))
    added = sorted(set(current) - set(baseline))
    changed_all = sorted(
        sym for sym in set(baseline) & set(current) if baseline[sym][0] != current[sym][0]
    )

    removed = [s for s in removed_all if not is_ignored(s)]
    changed = [s for s in changed_all if not is_ignored(s)]
    ignored_count = (len(removed_all) - len(removed)) + (len(changed_all) - len(changed))
    unchanged = len(baseline) - len(removed_all) - len(changed_all)

    summary = (
        f"KMI CRC check ({baseline_path.name}): baseline={len(baseline)} current={len(current)} "
        f"unchanged={unchanged} changed={len(changed)} removed={len(removed)} added={len(added)}"
    )
    if ignored_count:
        summary += f" ignored={ignored_count}"
    print(summary)

    vendor_removed: List[str] = []
    vendor_changed: List[str] = []
    if vendor_syms:
        vendor_removed = [s for s in removed if s in vendor_syms]
        vendor_changed = [s for s in changed if s in vendor_syms]
        vendor_present = sum(1 for s in vendor_syms if s in current)
        print(
            f"Vendor symbol list hits ({len(vendor_syms)} tracked, {vendor_present} present): "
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

    if args.vendor_only and vendor_syms:
        failing = bool(vendor_changed or vendor_removed)
    else:
        failing = bool(changed or removed)

    if failing:
        print(
            "\nERROR: KMI/ABI regression detected (CRC changed or symbol removed).",
            file=sys.stderr,
        )
        return 1

    print("PASS: No KMI symbol removals or CRC changes detected.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
