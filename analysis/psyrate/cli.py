"""Command line: ``python -m psyrate <command> <data dir>``.

    check    <dir>              consistency checks for every session (trial order, missing trials, MUSHRA letters)
    summary  <dir> [--by col]   descriptive statistics per scale/item and condition
    export   <dir> <out.csv>    all sessions combined into one long-format CSV (training excluded by default)
    plots    <dir> <out dir>    quick-look PNGs
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

import pandas as pd

from . import io, plots, stats


def _load(args) -> list[io.Session]:
    sessions = io.load_sessions(args.dir, completed_only=not args.all, include_auto=args.include_auto)
    if not sessions:
        print(f"no sessions found in {args.dir} (use --all / --include-auto to include aborted or auto-responder runs)")
    return sessions


def cmd_check(args) -> int:
    bases = io.find_sessions(args.dir)
    bad = 0
    for base in bases:
        s = io.load_session(base)
        status = "ok" if not s.problems else f"{len(s.problems)} problem(s)"
        print(f"{base.name}: {s.meta.get('status')}, {s.ratings['trial_index'].nunique()} trials rated, {status}")
        for p in s.problems:
            print("   -", p)
        bad += bool(s.problems)
    print(f"{len(bases)} session(s), {bad} with problems")
    return 1 if bad else 0


def cmd_summary(args) -> int:
    sessions = _load(args)
    if not sessions:
        return 1
    df = io.combine_ratings(sessions, include_training=args.training)
    by = ["scale", "item"] + (args.by or [c for c in df.columns if c.startswith("condition_") and (df[c] != "").any()])
    pd.set_option("display.width", 200)
    print(stats.describe(df, by).to_string(index=False, float_format=lambda v: f"{v:.2f}"))
    print()
    print(stats.listening_behaviour(df).to_string(index=False, float_format=lambda v: f"{v:.2f}"))
    if (df["scale_type"] == "mushra").any():
        print("\nMUSHRA post-screening (BS.1534-3):")
        print(stats.mushra_postscreen(df).to_string(index=False))
    return 0


def cmd_export(args) -> int:
    sessions = _load(args)
    if not sessions:
        return 1
    df = io.combine_ratings(sessions, include_training=args.training)
    df.to_csv(args.out, index=False)
    print(f"wrote {len(df)} rows from {len(sessions)} session(s) to {args.out}")
    return 0


def cmd_plots(args) -> int:
    sessions = _load(args)
    if not sessions:
        return 1
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    df = io.combine_ratings(sessions, include_training=args.training)
    conds = [c for c in df.columns if c.startswith("condition_") and (df[c] != "").any()]
    for (scale, item), sub in df[df["scale_type"] != "mushra"].groupby(["scale", "item"]):
        if conds:
            plots.condition_means(sub, conds[0], conds[1] if len(conds) > 1 else None, f"{scale} / {item}",
                                  str(out / f"{scale}_{item}.png"))
    if (df["scale_type"] == "mushra").any():
        plots.mushra_boxplot(df, path=str(out / "mushra.png"))
    for s in sessions:
        if s.pose is not None and not s.pose.empty:
            plots.head_yaw(s.pose, str(out / f"{s.base.name}_head_yaw.png"))
    print(f"plots written to {out}")
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="psyrate", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    def common(p):
        p.add_argument("dir", help="directory with PsyRate output (searched recursively)")
        p.add_argument("--all", action="store_true", help="include aborted sessions")
        p.add_argument("--include-auto", action="store_true", help="include -PsyAutoRespond test runs")
        p.add_argument("--training", action="store_true", help="include training trials")

    p = sub.add_parser("check"); p.add_argument("dir"); p.set_defaults(fn=cmd_check)
    p = sub.add_parser("summary"); common(p); p.add_argument("--by", nargs="*"); p.set_defaults(fn=cmd_summary)
    p = sub.add_parser("export"); common(p); p.add_argument("out"); p.set_defaults(fn=cmd_export)
    p = sub.add_parser("plots"); common(p); p.add_argument("out"); p.set_defaults(fn=cmd_plots)
    args = ap.parse_args(argv)
    return args.fn(args)


if __name__ == "__main__":
    sys.exit(main())
