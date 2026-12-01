"""Quick-look plots (matplotlib). Intended for checking data, not for publication figures."""
from __future__ import annotations

import pandas as pd

from .stats import describe


def _plt():
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    return plt


def condition_means(df: pd.DataFrame, x: str, hue: str | None = None, title: str = "", path: str | None = None):
    """Mean +- 95 % CI of ``value`` per level of ``x`` (and ``hue``)."""
    plt = _plt()
    by = [x] + ([hue] if hue else [])
    d = describe(df, by)
    fig, ax = plt.subplots(figsize=(6, 4))
    groups = d.groupby(hue) if hue else [("", d)]
    n = len(groups) if hue else 1
    for i, (name, g) in enumerate(groups):
        offs = (i - (n - 1) / 2) * 0.12
        xs = range(len(g))
        ax.errorbar([v + offs for v in xs], g["mean"], yerr=[g["mean"] - g["ci_low"], g["ci_high"] - g["mean"]],
                    fmt="o", capsize=4, label=str(name) if hue else None)
        ax.set_xticks(list(xs), g[x].astype(str))
    ax.set_xlabel(x)
    ax.set_ylabel("rating (mean ± 95% CI)")
    ax.set_title(title)
    if hue:
        ax.legend(title=hue)
    fig.tight_layout()
    if path:
        fig.savefig(path, dpi=150)
    return fig


def mushra_boxplot(df: pd.DataFrame, condition: str = "stimulus", path: str | None = None):
    plt = _plt()
    m = df[df["scale_type"] == "mushra"]
    order = m.groupby(condition)["value"].median().sort_values(ascending=False).index
    fig, ax = plt.subplots(figsize=(max(5, len(order) * 0.9), 4))
    ax.boxplot([m.loc[m[condition] == c, "value"].dropna() for c in order], tick_labels=list(order))
    ax.set_ylim(0, 100)
    for y in (20, 40, 60, 80):
        ax.axhline(y, color="0.85", lw=0.8, zorder=0)
    ax.set_ylabel("MUSHRA score")
    fig.tight_layout()
    if path:
        fig.savefig(path, dpi=150)
    return fig


def head_yaw(pose: pd.DataFrame, path: str | None = None):
    """Head yaw over time, useful to check whether participants explored the scene."""
    plt = _plt()
    h = pose[pose["device"] == "head"]
    fig, ax = plt.subplots(figsize=(8, 3))
    ax.plot(h["t_ms"] / 1000.0, h["yaw"], lw=0.8)
    ax.set_xlabel("time (s)")
    ax.set_ylabel("head yaw (deg)")
    fig.tight_layout()
    if path:
        fig.savefig(path, dpi=150)
    return fig
