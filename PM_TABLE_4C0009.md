# PM Table `0x004C0009` — Field Map

> **Scope:** This field map is for **PM Table version `0x004C0009` only**, observed on the **ASUS Vivobook S14 M3407HA, AMD Ryzen 7 260**. Offsets are **byte offsets** into the table; decoded fields are **`float32`** unless noted otherwise. Values are representative snapshots; some limits changed during testing. The cause was not isolated.
>
> Everything outside the VERIFIED subset is explicitly labelled. **No fake values are invented:** fields that cannot be verified are marked **UNAVAILABLE / UNKNOWN — not verified** and intentionally left unlisted.

---

## Overview

The [machine-readable registry](validation/hawkpoint/pm-table-4c0009.json)
records byte offsets, units, types, array strides, confidence and evidence.
An explicit `null` means the property is unconfirmed. The registry is a research
record and does not change which offsets the library reads.

| Property | Value | Confidence |
|---|---|---|
| Table version | `0x004C0009` | VERIFIED |
| Total size | 2816 bytes (`0xB00`) | VERIFIED |
| Field count | 704 × 32-bit fields | VERIFIED |
| Decoded field representation | Little-endian float32 for the fields below | VERIFIED |
| Source of truth | `/sys/kernel/ryzen_smu_drv/` (`ryzen_smu` module) | VERIFIED |

### Coverage

- **704** total 32-bit fields.
- **365** observed **constant** (stable across the observation window).
- **339** observed **dynamic** (change with load/state).
- Only a subset is decoded. See [previously misidentified fields](#previously-misidentified-fields).

---

## VERIFIED fields

| Offset | Field name | Type | Typical value | Confidence | Method |
|---|---|---|---|---|---|
| `0x0000` | STAPM LIMIT | float32 (W) | ~53–60 W (observed) | VERIFIED (read) | PM-table read |
| `0x0004` | STAPM VALUE | float32 (W) | ~5 W idle → up to limit under load (dynamic) | VERIFIED (read) | PM-table read |
| `0x0008` | FAST PPT LIMIT | float32 (W) | 60 W (fast PPT) | VERIFIED (read) | PM-table read |
| `0x000C` | FAST PPT VALUE | float32 (W) | Dynamic instantaneous fast-PPT power | VERIFIED (read) | PM-table read |
| `0x0010` | SLOW PPT LIMIT | float32 (W) | 30 W baseline; later observations varied | VERIFIED (read) | PM-table read and write/read correlation |
| `0x0014` | SLOW PPT VALUE | float32 (W) | Dynamic SMU slow-average power estimate | VERIFIED (read) | PM-table read |
| `0x0018` | Candidate APU SLOW LIMIT | float32 (W) | 54 W | LIKELY | Inherited interpretation; no independent setter attribution |
| `0x0040` | THM LIMIT CORE | float32 (°C) | 95 °C (thermal setpoint; firmware default) | VERIFIED (read) | PM-table read |
| `0x0044` | THM CORE VALUE | float32 (°C) | ~39 °C idle (dynamic) | VERIFIED (read) | PM-table read; vs k10temp |
| `0x07D8` | Slow PPT time constant TARGET | float32 (s) | 30.0 s (firmware default 5 s; hard-clamped to 30 s max) | VERIFIED | PM-table read; `--slow-time` clamp test |
| `0x08A4` | Per-core clock (×1000 = MHz, SMU-averaged) | float32 (GHz) | ~1.0 low end; tracks load | VERIFIED | vs `cpuN/scaling_cur_freq` |
| `0x09C4` | Candidate max clock | float32 (GHz) | 5.100 GHz (constant) | LIKELY | Matches SKU; limit not varied |

### Notes on selected fields

- **`0x0000 STAPM LIMIT`:** some acknowledged requests read back a different value. STT involvement is unconfirmed; see [SMU commands](SMU_COMMANDS.md).
- **`0x0010 SLOW PPT LIMIT`:** Sprint 1 observed a change from 30 W to around 45 W. Sprint 2 observed a separate 30→35 W change concurrent with a Fast PPT change; see [Research](RESEARCH.md).
- **`0x07D8`:** the observed slow-PPT time setting. Requests for 60/120/866/867 s all read back as 30 s on this firmware.
- **`0x08A4`** is SMU-averaged (low-pass); it does **not** track fast boost oscillation. Decode proof: `cpu0 = 3892 MHz → 0x08A4 ≈ 3.933`; `cpu0 = 4292 MHz → 0x08A4 ≈ 4.356`.

---

## Per-core arrays (verified)

On the tested laptop the arrays have **8 elements** (cores 0–7) of **`float32`**, with an **identity mapping**: table index `N` ↔ CPU `N`, for `N = 0..7`.

| Offset | Field name | Type | Elements | Mapping | Typical value | Confidence | Method |
|---|---|---|---|---|---|---|---|
| `0x0804` | Per-core power | float32 (W) | 8 | N ↔ CPU N | ~1 W idle → rises under load | VERIFIED | PM-table read |
| `0x0824` | Per-core voltage | float32 (V) | 8 | N ↔ CPU N | ~0.70–0.75 V idle | VERIFIED | PM-table read |
| `0x0844` | Per-core temperature | float32 (°C) | 8 | N ↔ CPU N | ~35 °C idle → ~60 °C under 8-core load | VERIFIED | PM-table read; vs k10temp |
| `0x08A4` | Per-core clock | float32 (GHz) | 8 | N ↔ CPU N | Load-dependent, SMU-averaged | VERIFIED | PM-table read; vs pinned CPU frequency |

### Per-core decode cross-checks

- **Clock:** use `0x08A4` (see VERIFIED fields above), **not** `0x0884`.
- **RAPL `core` subdomain** covers aggregate core energy on this machine. It is an independent cross-check and need not equal a sum of simultaneous SMU samples.

---

## Config block — UNVERIFIED candidates (`0x07D4`–`0x07EC`)

> Only `0x07D8` is confirmed in this region; the other entries' roles are unknown.

| Offset | Observed value | Hypothesised role | Confidence |
|---|---|---|---|
| `0x07D4` | — | UNKNOWN — not verified | HYPOTHESIZED |
| `0x07D8` | 30.0 | Slow PPT time setting | VERIFIED; see filter fit in [Research](RESEARCH.md) |
| `0x07DC` | 400 | UNKNOWN — candidate, unverified | HYPOTHESIZED |
| `0x07E0` | 400 | UNKNOWN — candidate, unverified | HYPOTHESIZED |
| `0x07E4` | 200 | UNKNOWN — candidate, unverified | HYPOTHESIZED |
| `0x07E8` | 600 | UNKNOWN — candidate, unverified | HYPOTHESIZED |
| `0x07EC` | 200 | UNKNOWN — candidate, unverified | HYPOTHESIZED |

The remaining entries are unverified candidates with no established semantics.

---

## Previously misidentified fields

These offsets were used **incorrectly** upstream and/or produce garbage. **Do not read or interpret them as the fields they were mistaken for.**

| Offset | Was (mis)used as | Reality | Evidence |
|---|---|---|---|
| `0x0918` | STAPM time constant (`STAPMTimeConst`) | Activity-dependent, semantics unknown | Changed with load independently of the time request. |
| `0x091C` | Slow PPT time | Activity-dependent, semantics unknown | Did not track `--slow-time`; `0x07D8` did. |

The upstream getters conflated dynamic data with time settings. No STAPM
time readback field has been confirmed on `0x004C0009`; the getter reports
unavailable (`null` in JSON).

---

## Fields intentionally unlisted (unknown)

- The verified subset is only part of the 704 slots surveyed.
- Their types, units, and semantics are **UNKNOWN — not verified** for this table.
- **Do not invent** field names, offsets, or units for them. Any future field map must add them only after VERIFIED measurement, with the same confidence-label discipline.
