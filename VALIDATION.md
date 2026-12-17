# Validation

## Hardware-free regression suites

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
bash test/run_sanitizer.sh gcc
bash test/run_sanitizer.sh clang
```

Linux tests require a Python 3 interpreter for the CLI suite.
They do not require root, an AMD CPU or a loaded driver.

| CTest suite | Cases per configuration | Coverage |
|---|---:|---|
| `adjust_status` | 23 checks | Status definitions, observed override, non-finite serialization |
| `pm_api` | 27 checks | Existing PM getters, table bounds, Hawk Point offsets and incompatible CPU family |
| `kmod` | 19 checks | Wrapped syscalls: partial read, EOF, EINTR, I/O, seek, size, allocation, and lock contention |
| `cli` | 17 test methods, with subcases | Real CLI, parser, API and mailbox code against a mock SMN transport: units, genuine 1 mW mismatch, signed/packed CO, unsupported schemas, truncated/failed refresh, old schemas, BIOS query faults, valid JSON/errors, stdout I/O failure, partial success and timeout/no replay |

The original 47 checks are retained. GCC 16.2.1 and Clang 23.1.7 each
ran four suites in Release, Debug and combined AddressSanitizer /
UndefinedBehaviorSanitizer builds (24 suite executions). Clang Static
Analyzer reported no Linux findings. Native Windows and static musl
runtime validation were not performed.

### Before and after

| Failure reproduced or identified before Sprint 2 | Regression and corrected behavior |
|---|---|
| Exact equality marked 12, 30 and 60 W as mismatches against integral readback. | Those powers, 20 W, fractional mW conversions and both float32 encodings verify. A real 1 mW difference is still a mismatch at these power levels. |
| Rejected adjustments could exit 0. | Distinct exit codes, preserving each result for mixed accepted and failed operations. |
| A 4-byte read into an 8-byte PM buffer could combine a new value with a stale one. | Exact-length read required; buffer unchanged on short/failed reads. |
| Failed refresh could reuse stale data and claim `VERIFIED`. | Freshness is explicit; stale/unavailable telemetry and readback are `null`, with a nonzero access/timeout result. |
| Mailbox polling could wait indefinitely. | Separate pre/post response deadlines; no submission after a pre-timeout and no replay after a post-timeout. BUSY is distinguished from timeout. |
| Readback mismatch could be called an override without an initial match. | `OVERRIDDEN` requires a confirmed earlier matching observation. |
| U32 values could be truncated; specialized signed CO values had implicit wrap rules. | Reject malformed or out-of-range values before narrowing; CO accepts signed int32 and unsigned packed words. |
| JSON was incomplete on errors and for several settings. | Schema 1 has all selected settings, units, nullable values, freshness and exit status. Runtime failures and invalid combinations produce parseable output. |
| The earlier Hawk Point fallthrough fix had no transport regression. | `--stapm-time` sends `0x18` and no `0x4E`; both are checked on the wire trace. |
| BIOS Interface Version query failures could be indistinguishable from valid metadata. | Checked API and CLI report timeouts, unsupported responses and access errors; legacy getter remains ABI-compatible. |
| Non-Hawk Point could decode the Hawk Point schema; stdout failures could return success. | Family/PM decoder mismatch yields unavailable fields and unsupported information mode; `/dev/full` produces exit 5. |

Seven isolated code mutations were each caught by the regression suite:
multiply-only equality, discarded command exit code, accepted short read,
stale confirmation, restored `0x4E` fallthrough, disabled mailbox deadline,
and truncation before unsigned range checking.

## Linux driver and concurrency

The installed `ryzen_smu` revision (`d298366`) was inspected. Its sysfs
`pm_table_size` attribute exposes a native `size_t`. A read of `pm_table`
requests a transfer and exports a whole buffer, or can report EOF on a
transfer error. The reader stages a whole snapshot; it retries only an
interrupted seek/read and does not stitch together short reads. The driver
caches transfers behind a jiffy-based gate. A 25 ms gap covers the gate
for this client's own accesses at x86 kernel `HZ >= 100`; it cannot make
the driver's shared cache coherent with independent clients.

The kernel's PCI mutex protects individual index/data accesses; the SMU
mutex protects the driver's command helper, not user-space raw sysfs
`smn` transactions. The driver has shared result state and does not expose
an atomic transaction for this raw interface. The fork holds an advisory
lock on the `smn` inode for the lifetime of a Linux kmod access context.
A second cooperating context reports an access error while it is held.
This lock does not cover noncooperating processes, the direct PCI path or
kernel-initiated commands. Serialize accesses within one API context too.
Mailbox waits are 250 ms per response phase; userspace cannot preempt a
kernel transport call stuck in the kernel. No kernel driver was modified.
On the live system a second CLI reader returned access error 5 while an
API context held the lock. Eight interleaved API/CLI sample pairs succeeded
when each API sample released the context before the next reader ran.
The periodic Python example follows this pattern and skips failed snapshots.

## Live Linux validation and limits

- Read-only CLI verified current 2816-byte table `0x004C0009`, BIOS
  interface 18, eight decoded Hawk Point slots and `null` for unconfirmed
  STAPM time. Hardware float encodings were cross-checked.
- [Research](RESEARCH.md) includes 1,447 baseline-experiment rows and
  1,538 independent-experiment rows, with reproducible filter fits,
  measured onset, an observed safety abort, and anonymized trace evidence
  for a paired limit change. The responsible writer is unknown.
- The direct `--slow-time=867` request was acknowledged but yielded a
  30 s readback and exit 2. The other settings matched the baseline.
- No TLP or platform profile changes, AC unplug, actual system suspend
  or system-wide D-Bus restart were induced in the live tests.
