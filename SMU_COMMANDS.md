# SMU commands and results

Source: command routing in `lib/api.c`, transport in `lib/nb_smu_ops.c`,
and observations on Ryzen 7 260 / Vivobook S14 M3407HA. Offsets are from
PM table `0x004C0009`, not mailbox command identifiers.

| CLI option | Evidence on the tested laptop |
|---|---|
| `--stapm-limit` | Requests were acknowledged, but `0x0000` sometimes differed from the request. A differing first observation is `MISMATCH`. The source of the difference is unknown. |
| `--fast-limit`, `--slow-limit` | `0x0008` and `0x0010` are readback, in W. An accepted limit and matching readback say nothing about the thermal behavior of a workload. |
| `--slow-time` | Command `0x17`; `0x07D8` reads in seconds. Requests for 60, 120, 866 and 867 s read back as 30 s (`MISMATCH`). This ceiling is an observation of the tested firmware. |
| `--stapm-time` | Hawk Point command `0x18`; the transport regression test checks that `0x4E` is not also sent. No readback field is confirmed (`ACCEPTED_UNVERIFIED` if acknowledged). |
| `--tctl-temp` | `0x0040`, °C. An earlier 95→85 °C reduction was confirmed. |

The CLI checks acknowledgments independently of a fresh PM snapshot. It
accepts the two float32 encodings observed for power conversion, with no
general tolerance. A value that could represent neighboring input steps is
not enough for confirmation. A failed refresh removes readback from all
settings and telemetry, even if a previous good snapshot is retained internally.

| Status | Interpretation |
|---|---|
| `VERIFIED` | Accepted and confirmed by matching current readback. |
| `ACCEPTED_UNVERIFIED` | Accepted; the current readback is missing or inconclusive. |
| `MISMATCH` | Accepted; current readback differs from the requested value. |
| `OVERRIDDEN` | Initially confirmed; a later observation differs. The one-readback CLI does not infer this status. |
| `UNSUPPORTED` | The CPU family or the command is unsupported. |
| `REJECTED` | The SMU reported failure, a missing prerequisite, or busy (`smu_response` distinguishes `BUSY`). |
| `UNKNOWN` | No definitive acknowledgment, for example due to an access error or timeout. |

### Exit codes

| Code | Meaning |
|---:|---|
| 0 | All requested settings verified, or the read-only operation completed. |
| 1 | At least one accepted setting could not be confirmed. |
| 2 | Readback mismatch or a confirmed override. |
| 3 | Unsupported family, command or PM schema in information mode. |
| 4 | Rejected or busy. |
| 5 | Access, snapshot or stdout I/O error. |
| 6 | Timeout. |
| 7 | Invalid or incompatible arguments. |

When multiple operations run, the highest code wins. Results for successful
settings remain visible when a later command fails; there is no rollback
implied by the CLI. Refresh and BIOS query errors participate in the exit
code. `schema_known: false` distinguishes a raw table read that succeeded
from a supported decoder. A failed write to stdout is reported on stderr;
the process exit code then takes precedence over any partial output.
