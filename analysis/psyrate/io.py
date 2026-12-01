"""Loading PsyRate output files.

Every session produces (base = ``<participant>_<experiment>_S<session>_<timestamp>``):

* ``base_ratings.csv``  long format, one row per rated item (see RATING_COLUMNS)
* ``base_events.csv``   every sequencer / audio / UI event with a timestamp
* ``base_pose.csv``     optional head + controller pose at a fixed rate
* ``base_session.json`` config copy, seed, trial order, versions, HMD info

All ``t_*`` columns are milliseconds since ``experiment_start`` (monotonic clock).
"""
from __future__ import annotations

import json
from dataclasses import dataclass, field
from pathlib import Path

import pandas as pd

#: Columns before the ``condition_*`` block. This is a contract with the UE plugin (FPsyDataLogger).
RATING_COLUMNS_BEFORE = [
    "participant", "session", "block", "training", "trial_index", "index_in_block", "repetition",
    "trial_id", "stimulus", "role", "position",
]
#: Columns after the ``condition_*`` block.
RATING_COLUMNS_AFTER = [
    "scale", "scale_type", "item", "value", "value_label", "rt_ms", "rt_offset_ms", "n_plays", "n_plays_total",
    "t_trial_on", "t_stim_on", "t_stim_off", "t_response",
]
EVENT_COLUMNS = ["participant", "session", "t_ms", "block", "trial_index", "event", "detail"]
POSE_COLUMNS = ["participant", "session", "t_ms", "trial_index", "device", "x_cm", "y_cm", "z_cm",
                "qw", "qx", "qy", "qz", "yaw", "pitch", "roll"]

_STRING_COLUMNS = {"participant": str, "block": str, "trial_id": str, "stimulus": str, "role": str, "position": str,
                   "scale": str, "scale_type": str, "item": str, "value_label": str}


class FormatError(ValueError):
    """Raised when a file does not follow the PsyRate output contract."""


@dataclass
class Session:
    base: Path
    meta: dict
    ratings: pd.DataFrame
    events: pd.DataFrame
    pose: pd.DataFrame | None = None
    problems: list[str] = field(default_factory=list)

    @property
    def participant(self) -> str:
        return self.meta.get("participant", "")

    @property
    def completed(self) -> bool:
        return bool(self.meta.get("completed", False))

    @property
    def condition_columns(self) -> list[str]:
        return [c for c in self.ratings.columns if c.startswith("condition_")]

    def trial_order(self) -> pd.DataFrame:
        """Planned presentation order from the session JSON."""
        return pd.DataFrame(self.meta.get("trial_order", []))


def _base_from(path: str | Path) -> Path:
    p = Path(path)
    name = p.name
    for suffix in ("_ratings.csv", "_events.csv", "_pose.csv", "_session.json"):
        if name.endswith(suffix):
            return p.with_name(name[: -len(suffix)])
    return p


def read_ratings(path: str | Path) -> pd.DataFrame:
    df = pd.read_csv(path, dtype=_STRING_COLUMNS, keep_default_na=False, na_values={"value": [""], "rt_ms": [""],
                     "rt_offset_ms": [""], "t_stim_on": [""], "t_stim_off": [""], "t_trial_on": [""], "t_response": [""]})
    cols = list(df.columns)
    n_before, n_after = len(RATING_COLUMNS_BEFORE), len(RATING_COLUMNS_AFTER)
    if cols[:n_before] != RATING_COLUMNS_BEFORE or cols[-n_after:] != RATING_COLUMNS_AFTER:
        raise FormatError(f"{path}: unexpected ratings columns {cols}")
    middle = cols[n_before:len(cols) - n_after]
    if any(not c.startswith("condition_") for c in middle):
        raise FormatError(f"{path}: columns between 'position' and 'scale' must be condition_*: {middle}")
    for c in middle:
        df[c] = df[c].astype(str)
    df["training"] = df["training"].astype(int).astype(bool)
    df["value"] = pd.to_numeric(df["value"], errors="coerce").astype(float)
    return df


def read_events(path: str | Path) -> pd.DataFrame:
    df = pd.read_csv(path, dtype={"participant": str, "block": str, "event": str, "detail": str}, keep_default_na=False,
                     na_values={"trial_index": [""], "t_ms": [""]})
    if list(df.columns) != EVENT_COLUMNS:
        raise FormatError(f"{path}: unexpected events columns {list(df.columns)}")
    return df


def read_pose(path: str | Path) -> pd.DataFrame:
    df = pd.read_csv(path, dtype={"participant": str, "device": str}, keep_default_na=False, na_values={"trial_index": [""]})
    if list(df.columns) != POSE_COLUMNS:
        raise FormatError(f"{path}: unexpected pose columns {list(df.columns)}")
    return df


def load_session(path: str | Path) -> Session:
    """Load one session from any of its files (or the common base path)."""
    base = _base_from(path)
    with open(f"{base}_session.json", encoding="utf-8") as f:
        meta = json.load(f)
    ratings = read_ratings(f"{base}_ratings.csv")
    events = read_events(f"{base}_events.csv")
    pose_path = Path(f"{base}_pose.csv")
    pose = read_pose(pose_path) if pose_path.exists() else None
    s = Session(base=base, meta=meta, ratings=ratings, events=events, pose=pose)
    s.problems = check_session(s)
    return s


def find_sessions(directory: str | Path) -> list[Path]:
    return sorted(Path(p).parent / Path(p).name[: -len("_session.json")]
                  for p in Path(directory).rglob("*_session.json"))


def load_sessions(directory: str | Path, completed_only: bool = True, include_auto: bool = False) -> list[Session]:
    out = []
    for base in find_sessions(directory):
        s = load_session(base)
        if completed_only and not s.completed:
            continue
        if not include_auto and s.meta.get("auto_respond"):
            continue
        out.append(s)
    return out


def combine_ratings(sessions: list[Session], include_training: bool = False) -> pd.DataFrame:
    """Concatenate ratings of several sessions; condition columns are unioned."""
    if not sessions:
        return pd.DataFrame(columns=RATING_COLUMNS_BEFORE + RATING_COLUMNS_AFTER)
    df = pd.concat([s.ratings.assign(experiment=s.meta.get("experiment", "")) for s in sessions], ignore_index=True)
    for c in [c for c in df.columns if c.startswith("condition_")]:
        df[c] = df[c].fillna("")
    if not include_training:
        df = df[~df["training"]]
    return df.reset_index(drop=True)


def check_session(s: Session) -> list[str]:
    """Consistency checks between ratings, events and the planned trial order. Returns human-readable problems."""
    problems: list[str] = []
    order = s.trial_order()
    if order.empty:
        return ["session JSON has no trial_order"]
    rated = s.ratings.groupby("trial_index")["trial_id"].first()
    skipped = set(s.events.loc[s.events["event"] == "trial_skipped", "trial_index"].dropna().astype(int))
    for _, row in order.iterrows():
        idx = int(row["trial_index"])
        if idx in rated.index:
            if rated[idx] != row["trial_id"]:
                problems.append(f"trial {idx}: ratings say '{rated[idx]}', plan says '{row['trial_id']}'")
        elif s.completed and idx not in skipped:
            problems.append(f"trial {idx} ({row['trial_id']}) has no ratings and was not skipped")
    if s.completed and s.events["event"].iloc[-1] != "experiment_end":
        problems.append("completed session but events do not end with experiment_end")
    if (s.ratings["participant"] != s.participant).any():
        problems.append("participant column does not match session JSON")
    if "mushra_letters" in order.columns:
        for _, row in order.dropna(subset=["mushra_letters"]).iterrows():
            sub = s.ratings[s.ratings["trial_index"] == row["trial_index"]]
            for letter, stim in row["mushra_letters"].items():
                got = sub.loc[sub["item"] == letter, "stimulus"]
                if len(got) and got.iloc[0] != stim:
                    problems.append(f"trial {row['trial_index']}: letter {letter} is {got.iloc[0]}, plan says {stim}")
    return problems
