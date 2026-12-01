"""Descriptive statistics and common psychoacoustic post-processing."""
from __future__ import annotations

import numpy as np
import pandas as pd
from scipy import stats as _st


def describe(df: pd.DataFrame, by: list[str], value: str = "value", ci: float = 0.95) -> pd.DataFrame:
    """Mean, SD, N and a t-based confidence interval of ``value`` per group."""
    def _agg(x: pd.Series) -> pd.Series:
        x = x.dropna()
        n = len(x)
        mean = x.mean() if n else np.nan
        sd = x.std(ddof=1) if n > 1 else np.nan
        half = _st.t.ppf(0.5 + ci / 2, n - 1) * sd / np.sqrt(n) if n > 1 else np.nan
        return pd.Series({"n": n, "mean": mean, "sd": sd, "ci_low": mean - half, "ci_high": mean + half,
                          "median": x.median() if n else np.nan})
    return df.groupby(by, dropna=False)[value].apply(_agg).unstack().reset_index()


def zscore_within(df: pd.DataFrame, by: list[str] | None = None, value: str = "value", out: str = "value_z") -> pd.DataFrame:
    """Z-normalize ratings within participant (and optionally scale/item) to remove individual scale use."""
    by = by or ["participant", "scale", "item"]
    g = df.groupby(by, dropna=False)[value]
    df = df.copy()
    df[out] = (df[value] - g.transform("mean")) / g.transform("std").replace(0, np.nan)
    return df


def mushra_postscreen(df: pd.DataFrame, ref_threshold: float = 90.0, max_fraction: float = 0.15) -> pd.DataFrame:
    """ITU-R BS.1534-3 post-screening: flag assessors who rate the hidden reference below ``ref_threshold``
    for more than ``max_fraction`` of the test items. Returns one row per participant with ``exclude``."""
    ref = df[(df["scale_type"] == "mushra") & (df["role"] == "reference") & (~df["training"])]
    if ref.empty:
        return pd.DataFrame(columns=["participant", "n_items", "n_ref_below", "fraction", "exclude"])
    g = ref.groupby("participant")["value"]
    res = pd.DataFrame({"n_items": g.size(), "n_ref_below": g.apply(lambda v: int((v < ref_threshold).sum()))})
    res["fraction"] = res["n_ref_below"] / res["n_items"]
    res["exclude"] = res["fraction"] > max_fraction
    return res.reset_index()


def mushra_summary(df: pd.DataFrame, condition: str = "stimulus", exclude: list[str] | None = None) -> pd.DataFrame:
    """Mean/CI per MUSHRA condition (default: per stimulus; pass e.g. 'condition_codec')."""
    m = df[(df["scale_type"] == "mushra") & (~df["training"])]
    if exclude:
        m = m[~m["participant"].isin(exclude)]
    return describe(m, [condition])


def listening_behaviour(df: pd.DataFrame) -> pd.DataFrame:
    """Plays and response times per participant (one value per trial)."""
    per_trial = df.drop_duplicates(["participant", "session", "trial_index"])
    return per_trial.groupby("participant").agg(
        trials=("trial_index", "nunique"),
        plays_mean=("n_plays_total", "mean"),
        plays_max=("n_plays_total", "max"),
        rt_median_s=("rt_ms", lambda x: np.nanmedian(x) / 1000.0),
        rt_offset_median_s=("rt_offset_ms", lambda x: np.nanmedian(x) / 1000.0),
    ).reset_index()


def retest_reliability(df: pd.DataFrame, value: str = "value") -> pd.DataFrame:
    """Per participant and item: Pearson r between repetition 1 and 2 of the same trial (reliability)."""
    keys = ["participant", "block", "trial_id", "item"]
    rep = df.pivot_table(index=keys, columns="repetition", values=value, aggfunc="mean")
    if 1 not in rep.columns or 2 not in rep.columns:
        return pd.DataFrame(columns=["participant", "n", "r"])
    rows = []
    for p, sub in rep.reset_index().groupby("participant"):
        sub = sub.dropna(subset=[1, 2])
        r = sub[1].corr(sub[2]) if len(sub) > 2 else np.nan
        rows.append({"participant": p, "n": len(sub), "r": r})
    return pd.DataFrame(rows)
