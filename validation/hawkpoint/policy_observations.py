#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Summarize observed load onsets, filter headroom and setpoint changes."""

import argparse
import csv
from itertools import groupby
from pathlib import Path
from statistics import median

from slow_filter import exponential, intervals


def onset(load):
    high_samples = [p["pm_fast_w"] for p in load if 1 <= p["elapsed_s"] <= 1.8]
    if not high_samples:
        return None
    high = median(high_samples)
    limit = load[0]["slow_limit_w"]
    if high <= limit:
        return None
    threshold = high - 0.10 * (high - limit)
    armed = False
    for a, b, c in zip(load, load[1:], load[2:]):
        if a["pm_fast_w"] >= threshold:
            armed = True
        elif armed and max(a["pm_fast_w"], b["pm_fast_w"], c["pm_fast_w"]) < threshold:
            return a
    return None


def case_summary(case, records):
    load_raw = [row for row in records if row["phase"] == "load"]
    if not load_raw:
        return
    fields = ("fast_limit_w", "slow_limit_w", "slow_time_s")
    load = [{key: float(value) for key, value in row.items() if key not in {"phase", "case"}}
            for row in load_raw]
    initial = tuple(load[0][key] for key in fields)
    stop = len(load)
    for i, point in enumerate(load[1:], 1):
        setpoints = tuple(point[key] for key in fields)
        if setpoints == initial:
            continue
        stop = i
        a, b = load_raw[i - 1:i + 1]
        steps = list(intervals([a, b]))
        predictions = [next(exponential(tau, float(a["pm_slow_w"]), steps))
                       for tau in (initial[2], setpoints[2])]
        print(f"{case}: limits {initial} -> {setpoints} at {point['elapsed_s']:.3f}s; "
              f"S {float(a['pm_slow_w']):.3f} -> {point['pm_slow_w']:.3f} W; "
              f"no-reset one-step old/new tau {predictions[0]:.3f}/{predictions[1]:.3f} W")
        break
    point = onset(load[:stop])
    if point:
        _, limit, tau = initial
        start = load[0]["pm_slow_w"]
        previous = [float(row["pm_slow_w"]) for row in records if row["phase"] == "idle"]
        idle_end = previous[-1] if previous else start
        headroom = tau * (limit - point["pm_slow_w"])
        print(f"{case}: S_idle_end={idle_end:.3f} W onset={point['elapsed_s']:.3f}s "
              f"S_onset={point['pm_slow_w']:.3f} W B_onset={headroom:+.2f} J "
              f"Fast={point['pm_fast_w']:.2f}/{point['fast_limit_w']:.2f} W "
              f"STAPM={point['stapm_value_w']:.2f}/{point['stapm_limit_w']:.2f} W "
              f"Tctl={point['cpu_temp_c']:.2f}/{point['tctl_limit_c']:.2f} degC")
    else:
        print(f"{case}: no onset detected before first limit change or end of load")


def main(path):
    with path.open(newline="") as source:
        for case, rows in groupby(csv.DictReader(source), key=lambda row: row["case"]):
            case_summary(case, list(rows))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path, nargs="?",
                        default=Path(__file__).with_name("sprint3-series.csv"))
    main(parser.parse_args().trace)
