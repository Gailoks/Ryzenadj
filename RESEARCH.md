# Hawk Point hardware research

## Device and measurements

The measurements are from one ASUS Vivobook S14 M3407HA, AMD Ryzen 7 260
(8 cores, 16 threads), BIOS M3407HA.317, Linux 7.3.9-1-cachyos, with
`ryzen_smu` at `d298366`. PM table `0x004C0009` is 2816 bytes. Results are
specific to that device and firmware combination.

- **Verified:** the slow-time setting moves the float32 field at `0x07D8`.
  Requests for 60, 120 and 866 seconds read back as 30 s in Sprint 1.
  In the final acceptance check `--json --slow-time=867` returned SMU
  `OK` (`api_rc: 0`), readback `30`, status `MISMATCH`, exit `2`. A second
  snapshot confirmed unchanged Fast PPT, Slow PPT, slow-time and Tctl.
  The readback rules out a verified 867 s setting on this device; the
  controller's behavior must be established from the independent traces.
- **Verified:** the previous time getters used `0x0918` and `0x091C`, which
  varied with activity rather than tracking the time settings. No STAPM
  time readback field has been confirmed. The per-core clock at `0x08A4`
  tracked pinned-CPU frequency changes on a GHz scale; it is
  SMU-averaged rather than an instantaneous frequency.
- **Verified:** 30 W and 60 W measured at `0x0010` and `0x0008` can be
  represented as `30.000001907348633` and `60.000003814697266` respectively.
  Those are float32 conversion effects, not changes in setpoint.
- **Unknown:** the mechanism behind STAPM readback differences. A first
  sample that differs from the request does not show that STT or any other
  policy overwrote it. The RAPL `core` domain is aggregate core energy on
  this device; the Sprint 2 comparison uses the **package** domain.

## Sprint 2: CPU-only step responses

The test laptop stayed on AC in `performance`. External power-policy
services were inactive during the trial. Baseline Fast/Slow/slow-time/Tctl
was 60 W / 30 W / 30 s / 85 °C.
The first 120 s of idle produced 480 snapshots without a limit change.

For each case the trial confirmed the requested settings, sampled the
specified idle interval, then started `stress-ng --cpu N --cpu-method sqrt`
with a finite duration. Raw data were sampled approximately every 250 ms:
k10temp Tctl, package `energy_uj` and its wrap range, and fresh firmware
Fast/Slow PPT settings and power estimates. The load was terminated at
Tctl 80 °C; the thermal setpoint was kept at 85 °C throughout. A time-capped
systemd unit stopped the workload and restored the saved settings in its
stop handler. The normal service was then restarted.

| Trace | Slow / Fast request (W) | Slow time (s) | Pre-idle (s) | Workers | Planned load (s) | Detected onset (s) |
|---|---:|---:|---:|---:|---:|---:|
| `p12-t5` | 12 / 25 | 5 | 15 | 8 | 18 | 2.00 |
| `p12-t10` | 12 / 30 | 10 | 15 | 8 | 24 | 2.00 |
| `p20-t5-short` | 20 / 35 | 5 | 5 | 8 | 26 | 2.75 |
| `p20-t5-long` | 20 / 35 | 5 | 35 | 8 | 26 | 3.50 |
| `p20-t10-half` | 20 / 35 | 10 | 15 | 4 | 30 | 7.75 |
| `p30-t30` | 30 / 35 | 30 | 15 | 8 | 65 | Censored at 10.50 s |

Recompute the results from the anonymized
[raw trace](validation/hawkpoint/sprint2-series.csv):

```sh
python3 validation/hawkpoint/analyze.py
```

The detection rule uses the first of three consecutive samples below
`P_high - 0.1 × (P_high - P_limit)` after reaching that threshold. `P_high`
is the median PM Fast power at 1–1.8 s; `P_idle` is the median over the
last 5 s of each pre-idle phase. The analyzer censors measurements at the
first limit change. On the five evaluated traces, median high PM power
was 25.00, 30.00, 35.00, 35.00 and 28.23 W; estimated package RAPL power
over the same intervals was 25.01, 30.00, 35.01, 35.00 and 28.12 W.

| Model | Step-input prediction | MAE (s) | RMSE (s) |
|---|---|---:|---:|
| Fully charged energy reserve | `P_limit × tau / (P_high - P_limit)` | 6.18 | 8.10 |
| Exponential mean initialized at idle | `tau × ln((P_high - P_idle) / (P_high - P_limit))` | 1.13 | 1.47 |
| Rectangular window with idle history | `tau × (P_limit - P_idle) / (P_high - P_idle)` | 0.74 | 0.88 |

The rectangular prediction fits these **onsets** best. This does not show
that the firmware uses a rectangular average. The direct telemetry test
below answers that different question. The onset data count against the
fully charged reserve formula under its stated assumptions.

## Sprint 3: reconstructing `PPT VALUE SLOW`

For every adjacent pair in a phase, the input is package RAPL power
`P = ((E_next - E) mod wrap_uj) / (10^6 × dt)`, using the recorded times
and counter range. This assumes at most one wrap between samples. Starting
from the phase's first measured `pm_slow_w`, the analyzer advances without
reinitialization inside the phase:

```text
S_next = S × exp(-dt/tau) + P × (1 - exp(-dt/tau))
```

The primary comparison uses the recorded setting, with no fitted parameter.
Phase fits minimize squared error separately. The rectangular model
integrates the same piecewise-constant RAPL power over the last `tau`
seconds; it is scored only once a complete window is available, and both
models are compared on that exact subset.

```sh
python3 validation/hawkpoint/slow_filter.py
```

| Recorded tau | Phase fits on Sprint 2 traces |
|---:|---:|
| 5 s | 5.097–5.229 s |
| 10 s | 10.129–10.170 s |
| 30 s | 30.398–31.616 s |

Across 13 phases (1,434 predictions, excluding their initial samples),
exponential RMSE is **0.0854 W**. On the 914 shared full-window predictions
it is **0.0319 W**, compared with **1.7024 W** for the rectangular model.
The 31.616 s fit comes from the low-variation persistence/idle trace.
The filter identifies the reported Slow PPT value on this platform. It
does not by itself identify which input or state triggers enforcement.

### Energy-equivalent state

For fixed limit `L` and time constant `tau`, define the signed headroom
`B = tau × (L - S)` in joules. Substituting `dS/dt = (P - S)/tau` gives:

```text
dB/dt = L - P - B/tau
B_next = B × exp(-dt/tau) + tau × (L - P) × (1 - exp(-dt/tau))
```

This is a change of variables, not an independently discovered firmware
reserve. At steady idle, `B = tau × (L - P_idle)`, not `tau × L`; the
fully charged, non-leaking reserve approximation in the old onset test
is therefore a different model. `B=0` is exactly `S=L` and cannot explain
a reproducible onset with `B>0` on its own. If `S` is carried through an
instantaneous setting change, the coordinate `B` jumps with `L` or `tau`
without requiring the underlying filter state to reset. A separate
threshold, another limiter, a term that anticipates future power, and
measurement latency are distinct possibilities; the fit alone cannot
pick one.

### Independent hardware traces

Sprint 3 recorded 1,538 snapshots on the same laptop, about 200 ms apart,
using fresh RyzenAdj snapshots, package RAPL and k10temp. All clocks are
relative to the first sample and counter values are rebased modulo the
exported range. The machine remained on AC in `performance`; external
power-policy services were inactive during measurement. A time-capped
systemd unit restored the original settings and service state.
The software stop was 78 °C and the measured maximum was 65.125 °C.
The thermal setpoint stayed at 85 °C.

| Case | Fast / Slow / tau | Workload |
|---|---|---|
| Short and long idle, two repeats each | 25 W / 16 W / 5 s | Four `stress-ng` CPU workers (`sqrt`); 5 s conditioning pulse, 2 or 23 s idle, then 13 s load |
| Continuous | 27 W / 19 W / 10 s | Six workers for 24 s after 15 s idle |
| Time change | 25 W / 17 W / 10→5 s | Four workers for 15 s; change slow-time at ~4.6 s |
| Target change | 25 W / 17→13 W / 10 s | Same workload; change Slow PPT at ~4.6 s |
| Override probe | 35 W / 30 W / 30 s | Eight workers after 15 s idle; stopped at the first changed limit |

```sh
python3 validation/hawkpoint/slow_filter.py validation/hawkpoint/sprint3-series.csv
python3 validation/hawkpoint/policy_observations.py
```

The [new trace](validation/hawkpoint/sprint3-series.csv) gives **0.0739 W**
exponential RMSE over 1,510 predictions in 28 segments. On 610 shared
full-window samples it gives **0.0404 W**, versus **2.2420 W** for the
rectangular model. The four repeated load phases fit 5.073–5.215 s;
the continuous phase fits 10.090 s and the override probe load fits 30.351 s.
The reconstruction is initialized once per phase (and at a change of tau);
the separate transition check below does not reinitialize at the change.

| Load | Slow value at end of preceding idle (W) | Detected onset (s) | Slow value at onset (W) | `B` at onset (J) |
|---|---:|---:|---:|---:|
| 2 s idle, A | 12.655 | 1.600 | 15.452 | +2.74 |
| 23 s idle, A | 5.075 | 3.800 | 15.457 | +2.71 |
| 2 s idle, B | 12.575 | 1.600 | 15.427 | +2.87 |
| 23 s idle, B | 8.020 | 3.000 | 15.418 | +2.91 |
| 24 s continuous | 8.530 | 8.000 | 18.543 | +4.57 |

The longer idle left a lower filter state and prolonged the boost in both
pairs. The onset rule is the same three-sample rule used for Sprint 2,
applied to the load segment before any setting change. Its sampling
granularity is about 0.2 s. After onset, Fast PPT power tapered toward the
Slow PPT target. In the four pulses, the Fast and STAPM power estimates at
onset were below their 25 W reported limits; Slow PPT power was still
0.54–0.58 W below target. In the continuous run STAPM was close to its
27 W limit before onset, so a STAPM contribution cannot be isolated by
that run alone. Tctl at the five onsets was 55.62–60.12 °C, well below
85 °C; this excludes reaching the reported CPU thermal setpoint, not
other sensors or limits. The repeated early taper is consistent with
Slow PPT regulation beginning at positive headroom. These traces do not
identify the hidden threshold or separate an anticipatory controller
from another firmware limiter.

At the direct Slow PPT setting change, `S` moved 12.402→12.796 W, versus
12.692 W from the preceding sample with no reset. At `tau` 10→5 s it
moved 13.063→13.483 W; carrying the preceding state through the interval
with the old or new coefficient gives 13.338 or 13.607 W, respectively.
The observed values are consistent with state retention at this
sampling resolution. In particular, neither transition shows a reset
toward zero, instantaneous package power, or the new setpoint.
This tested a direct Slow PPT target write. It did not induce a TLP
profile change, which may change firmware policy independently.

### Tracing an override

The Sprint 2 change from Fast/Slow 35/30→45/35 W was not reproduced.
Sprint 3 did reproduce a paired change, **35/30→33/28 W**, at about
10.4 s of the probe (30 s time setting unchanged). Load was stopped
after the first changed snapshot. The sampled state changed from
14.628→14.763 W, close to the 14.760 W no-reset prediction. The
[markers](validation/hawkpoint/sprint3-events.txt) and
[override window](validation/hawkpoint/sprint3-override-window.csv)
use a common monotonic clock. The first changed sample's timestamp
precedes its PM-table read, so the window includes that read.

An isolated ftrace instance recorded the function tracer with
`trace_clock=mono`. It included `smn_store`, `smu_send_command`,
`smu_read_pm_table`, `amd_smn_write`, `platform_profile_store`,
`asus_wmi_platform_profile_set`, `asus_wmi_evaluate_method`,
`asus_wmi_evaluate_method3`, `acpi_evaluate_object`, and
`acpi_evaluate_dsm`. The trace retained all 100,630 records with no
reported overruns. In the bracket between the last unchanged and
first changed measurements, the 58 raw sysfs SMN store entries were
all from the read-only telemetry process (raw addressing and SMU queries);
the kernel SMU command caller was `smu_transfer_table_to_dram`.
There was also one `acpi_device_set_power` evaluation in IRQ context.
No traced platform-profile setter, ASUS WMI policy setter or
`amd_smn_write` was observed in that bracket. Nearby WMI calls were
fan readings. Function entry records do not expose mailbox payloads,
ACPI method arguments or internal EC/SMU decisions. The ACPI call is
temporal correlation only. The original override's writer and the
cause of this new paired change remain **unknown**.

## Persistence and operating limits

The 12 W and 20 W targets showed measurable throttling in these CPU-only
conditions; the first five runs peaked at 65.25 °C. On the 30 W run, the
initial readback matched Fast 35 W / Slow 30 W, then the two fields changed
to 45 W / 35 W after ~10.50 s under load, with slow-time still at 30 s.
This is an observed **override** in a time series. Its source is unknown.
Load was stopped at 80.0 °C around 17.7 s; the last completed sample was
79.375 °C. No longer sustained load was claimed. The earlier report of
Slow 30→45 W does not have an identified cause either.

The common Fast PPT request of 35 W is a reduction that was exercised
under monitored CPU loads. It is neither an enforceable ceiling nor a
general thermal qualification. AC transitions, suspend/resume and
platform or TLP profile changes were not induced in these live trials.
See [Validation](VALIDATION.md) for test coverage.
