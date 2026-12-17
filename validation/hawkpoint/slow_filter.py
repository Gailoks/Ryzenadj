#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Compare Slow PPT telemetry with RAPL-driven filters, phase by phase."""

import argparse
import csv
from itertools import groupby
import math
from pathlib import Path


def read_phases(path):
    with path.open(newline="") as source:
        rows = csv.DictReader(source)
        key = lambda row: (row["case"], row["phase"], float(row["slow_time_s"]))
        for label, group in groupby(rows, key):
            yield label, list(group)


def intervals(rows):
    for a, b in zip(rows, rows[1:]):
        t0, t1 = float(a["elapsed_s"]), float(b["elapsed_s"])
        wrap = int(a["wrap_uj"])
        if t1 <= t0 or wrap <= 0 or wrap != int(b["wrap_uj"]):
            raise ValueError("invalid timestamps or changing energy counter range")
        delta = (int(b["package_energy_uj"]) - int(a["package_energy_uj"])) % wrap
        yield t0, t1, delta / (1_000_000 * (t1 - t0)), float(b["pm_slow_w"])


def exponential(tau, state, steps):
    for start, end, power, _ in steps:
        state += (power - state) * -math.expm1(-(end - start) / tau)
        yield state


def rectangular(tau, steps):
    """Integrate the same RAPL intervals, only where a full window is known."""
    left = 0
    energy = 0
    for index, (start, end, power, _) in enumerate(steps):
        energy += (end - start) * power
        cutoff = end - tau
        if cutoff < steps[0][0]:
            yield None
            continue
        while left < index and steps[left][1] <= cutoff:
            a, b, p, _ = steps[left]
            energy -= (b - a) * p
            left += 1
        a, _, p, _ = steps[left]
        yield (energy - (cutoff - a) * p) / tau


def rmse(errors):
    return math.sqrt(math.fsum(x * x for x in errors) / len(errors)) if errors else math.nan


def fit_tau(tau, start, steps):
    """Minimize phase squared error; the main comparison uses the setpoint."""
    def loss(candidate):
        return rmse([x - step[3] for x, step in zip(exponential(candidate, start, steps), steps)])

    low, high = tau / 4, tau * 4
    for _ in range(64):
        a, b = (2 * low + high) / 3, (low + 2 * high) / 3
        if loss(a) < loss(b):
            high = b
        else:
            low = a
    return (low + high) / 2


def main(path):
    all_exp, common_exp, common_rect = [], [], []
    print("case phase samples tau_s fitted_s exp_rmse_W common_samples")
    for (case, phase, tau), rows in read_phases(path):
        steps = list(intervals(rows))
        if not steps or tau <= 0:
            continue
        state = float(rows[0]["pm_slow_w"])
        exp = [value - step[3] for value, step in zip(exponential(tau, state, steps), steps)]
        count = 0
        for exp_error, rect, (_, _, _, observed) in zip(exp, rectangular(tau, steps), steps):
            if rect is not None:
                common_exp.append(exp_error)
                common_rect.append(rect - observed)
                count += 1
        all_exp.extend(exp)
        print(f"{case} {phase} {len(steps)} {tau:g} {fit_tau(tau, state, steps):.3f} "
              f"{rmse(exp):.4f} {count}")
    print(f"exponential all: n={len(all_exp)} RMSE={rmse(all_exp):.4f} W")
    print(f"shared full windows: n={len(common_exp)} exponential RMSE={rmse(common_exp):.4f} W "
          f"rectangular RMSE={rmse(common_rect):.4f} W")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path, nargs="?", default=Path(__file__).with_name("sprint2-series.csv"))
    main(parser.parse_args().trace)
