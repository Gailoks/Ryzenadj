#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Compare step-response onset predictions with the Sprint 2 traces."""

import csv
from itertools import groupby
import math
from pathlib import Path
from statistics import mean, median
import sys


def load(path):
    with path.open(newline="") as trace:
        for row in csv.DictReader(trace):
            yield row["case"], row["phase"], {k: float(v) for k, v in row.items()
                                             if k not in {"case", "phase"}}


def first_drop(points, threshold):
    """First of three subthreshold samples after reaching high power."""
    above = False
    run = []
    for point in points:
        if point["pm_fast_w"] >= threshold:
            above = True
            run.clear()
        elif above:
            run.append(point["elapsed_s"])
            if len(run) == 3:
                return run[0]
    return None


def energy_power(points):
    steps = [(b["package_energy_uj"] - a["package_energy_uj"]) % a["wrap_uj"]
             for a, b in zip(points, points[1:])]
    duration = points[-1]["elapsed_s"] - points[0]["elapsed_s"]
    return sum(steps) / (1e6 * duration)


def main(path):
    print("case idle_W high_W RAPL_high_W onset_s reserve_s EWMA_s window_s")
    errors = []
    for case, group in groupby(load(path), key=lambda row: row[0]):
        items = list(group)
        idle = [point for _, phase, point in items if phase == "idle"]
        load_points = [point for _, phase, point in items if phase == "load"]
        if not load_points:
            continue
        high_phase = [p for p in load_points if 1 <= p["elapsed_s"] <= 1.8]
        idle_w = median(p["pm_fast_w"] for p in idle if p["elapsed_s"] >= idle[-1]["elapsed_s"] - 5)
        high_w = median(p["pm_fast_w"] for p in high_phase)
        slow, tau = load_points[0]["slow_limit_w"], load_points[0]["slow_time_s"]
        limits = ("slow_limit_w", "fast_limit_w", "slow_time_s")
        for index, point in enumerate(load_points):
            if any(point[k] != load_points[0][k] for k in limits):
                print(f"{case}: censored by limit change at {point['elapsed_s']:.2f}s")
                load_points = load_points[:index]
                break
        onset = first_drop(load_points, high_w - 0.10 * (high_w - slow))
        if onset is None or not idle_w < slow < high_w:
            continue
        predictions = (slow * tau / (high_w - slow),
                       tau * math.log((high_w - idle_w) / (high_w - slow)),
                       tau * (slow - idle_w) / (high_w - idle_w))
        errors.append(tuple(value - onset for value in predictions))
        cells = idle_w, high_w, energy_power(high_phase), onset, *predictions
        print(case, *[f"{value:.2f}" for value in cells])
    for label, residuals in zip(("reserve", "EWMA", "window"), zip(*errors)):
        print(f"{label} n={len(residuals)} MAE={mean(map(abs, residuals)):.2f}s "
              f"RMSE={math.sqrt(mean(r ** 2 for r in residuals)):.2f}s")


if __name__ == "__main__":
    default = Path(__file__).with_name("sprint2-series.csv")
    main(Path(sys.argv[1]) if len(sys.argv) > 1 else default)
