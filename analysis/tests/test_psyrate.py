"""Tests for the analysis package.

Synthetic sessions are written in the exact UE output format. ``tests/data`` contains real sessions produced by the
UE plugin (headless auto-responder runs); those tests guard the column contract between C++ and Python.
"""
from __future__ import annotations

import csv
import json
from pathlib import Path

import numpy as np
import pandas as pd
import pytest

from psyrate import cli, io, stats

DATA = Path(__file__).parent / "data"


def write_session(tmp: Path, participant: str, ref_scores: list[float], completed: bool = True, swap: bool = False) -> Path:
    """Minimal MUSHRA + slider session written exactly like FPsyDataLogger does."""
    base = tmp / f"{participant}_demo_S1_20260101-120000"
    cond = ["condition_codec"]
    header = io.RATING_COLUMNS_BEFORE + cond + io.RATING_COLUMNS_AFTER
    rows, order = [], []
    t = 1000.0
    for i, ref in enumerate(ref_scores, start=1):
        letters = {"A": "ref", "B": "anchor", "C": "codecX"}
        if swap and i == 1:
            letters = {"A": "anchor", "B": "ref", "C": "codecX"}
        order.append({"trial_index": i, "block": "main", "index_in_block": i, "repetition": 1, "trial_id": f"item{i}",
                      "training": False, "mushra_letters": letters})
        written_letters = {"A": "ref", "B": "anchor", "C": "codecX"}  # what the "UE side" logged
        for pos, (letter, stim) in enumerate(written_letters.items(), start=1):
            role = {"ref": "reference", "anchor": "anchor"}.get(stim, "condition")
            value = {"ref": ref, "anchor": 20, "codecX": 60 + i}[stim]
            rows.append([participant, 1, "main", 0, i, i, 1, f"item{i}", stim, role, pos, stim,
                         "mu", "mushra", letter, value, "", 5000 + i, 1000, 1, 3, t, t + 10, t + 4000, t + 6000])
        t += 10000
    with open(f"{base}_ratings.csv", "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(header)
        w.writerows(rows)
    with open(f"{base}_events.csv", "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(io.EVENT_COLUMNS)
        w.writerow([participant, 1, "0.000", "", "", "experiment_start", ""])
        w.writerow([participant, 1, f"{t:.3f}", "", "", "experiment_end" if completed else "experiment_aborted", ""])
    meta = {"format": "psyrate-session/1", "experiment": "demo", "participant": participant, "session": 1, "seed": 1,
            "completed": completed, "status": "completed" if completed else "aborted", "auto_respond": False,
            "trial_order": order}
    Path(f"{base}_session.json").write_text(json.dumps(meta), encoding="utf-8")
    return base


@pytest.fixture
def two_sessions(tmp_path):
    write_session(tmp_path, "P01", [100, 95, 98, 100])
    write_session(tmp_path, "P02", [100, 70, 60, 92])  # fails post-screening (2/4 below 90)
    return tmp_path


def test_load_session_contract(two_sessions):
    s = io.load_session(next(two_sessions.glob("P01*_ratings.csv")))
    assert s.participant == "P01"
    assert s.completed
    assert s.condition_columns == ["condition_codec"]
    assert s.ratings["value"].dtype.kind == "f"
    assert s.ratings["training"].dtype == bool
    assert s.problems == []


def test_check_detects_letter_mismatch(tmp_path):
    write_session(tmp_path, "P03", [100], swap=True)
    s = io.load_session(next(tmp_path.glob("P03*_session.json")))
    assert any("letter" in p for p in s.problems)


def test_rejects_wrong_columns(tmp_path):
    p = tmp_path / "x_ratings.csv"
    p.write_text("participant,foo\nP1,1\n", encoding="utf-8")
    with pytest.raises(io.FormatError):
        io.read_ratings(p)


def test_load_sessions_filters_aborted(tmp_path):
    write_session(tmp_path, "P01", [100])
    write_session(tmp_path, "P09", [100], completed=False)
    assert [s.participant for s in io.load_sessions(tmp_path)] == ["P01"]
    assert len(io.load_sessions(tmp_path, completed_only=False)) == 2


def test_describe_ci(two_sessions):
    df = io.combine_ratings(io.load_sessions(two_sessions))
    d = stats.describe(df, ["stimulus"])
    anchor = d[d["stimulus"] == "anchor"].iloc[0]
    assert anchor["n"] == 8 and anchor["mean"] == 20 and np.isclose(anchor["sd"], 0)
    ref = d[d["stimulus"] == "ref"].iloc[0]
    assert ref["ci_low"] < ref["mean"] < ref["ci_high"]


def test_mushra_postscreen(two_sessions):
    df = io.combine_ratings(io.load_sessions(two_sessions))
    ps = stats.mushra_postscreen(df).set_index("participant")
    assert not ps.loc["P01", "exclude"]
    assert ps.loc["P02", "exclude"]
    assert ps.loc["P02", "n_ref_below"] == 2


def test_zscore_within(two_sessions):
    df = stats.zscore_within(io.combine_ratings(io.load_sessions(two_sessions)), by=["participant"])
    for _, g in df.groupby("participant"):
        assert abs(g["value_z"].mean()) < 1e-9


def test_retest_reliability():
    df = pd.DataFrame({"participant": ["P"] * 8, "block": ["b"] * 8, "trial_id": list("abcdabcd"), "item": ["x"] * 8,
                       "repetition": [1] * 4 + [2] * 4, "value": [1, 2, 3, 4, 1.1, 2.1, 2.9, 4.2]})
    r = stats.retest_reliability(df)
    assert r.iloc[0]["r"] > 0.95


def test_cli(two_sessions, tmp_path, capsys):
    assert cli.main(["check", str(two_sessions)]) == 0
    assert cli.main(["summary", str(two_sessions)]) == 0
    out = tmp_path / "all.csv"
    assert cli.main(["export", str(two_sessions), str(out)]) == 0
    assert len(pd.read_csv(out)) == 24
    assert "post-screening" in capsys.readouterr().out


# ------------------------------------------------------------------ real UE output
real_sessions = sorted(DATA.glob("*_session.json")) if DATA.exists() else []


@pytest.mark.skipif(not real_sessions, reason="no UE sample data in tests/data")
@pytest.mark.parametrize("session_json", real_sessions, ids=lambda p: p.name)
def test_real_ue_output(session_json):
    s = io.load_session(session_json)
    assert s.completed, s.meta.get("status")
    assert s.problems == [], s.problems
    order = s.trial_order()
    # every planned trial was rated, in the planned order
    rated = s.ratings.drop_duplicates("trial_index")[["trial_index", "trial_id"]]
    assert list(rated["trial_index"]) == list(order["trial_index"])
    assert list(rated["trial_id"]) == list(order["trial_id"])
    # responses come after the stimulus onset; offsets after onsets
    assert (s.ratings["t_response"] >= s.ratings["t_stim_on"]).all()
    has_off = s.ratings["t_stim_off"].notna()
    assert (s.ratings.loc[has_off, "t_stim_off"] >= s.ratings.loc[has_off, "t_stim_on"]).all()
    assert s.ratings["value"].notna().all()
    assert s.events["event"].iloc[0] == "experiment_start"
    assert s.events["event"].iloc[-1] == "experiment_end"
