# RyzenAdj-HawkPoint

Experimental RyzenAdj fork with telemetry and power-limit readback verified
on the AMD Ryzen 7 260 in the ASUS Vivobook S14 M3407HA. Based on
[FlyGoat/RyzenAdj](https://github.com/FlyGoat/RyzenAdj) commit `44438e1`.
The upstream license and attribution are retained; see [notices](NOTICE.md).

The validated environment is Linux with PM table `0x004C0009` (2816 bytes).
See [Compatibility](COMPATIBILITY.md) for the scope of testing.

Compared with upstream, this fork corrects the Hawk Point Slow PPT time and
per-core fields, validates complete PM snapshots, bounds mailbox response
waits, and reports setting acknowledgments and readback separately. The
[known limitations](KNOWN_ISSUES.md) include the observed 30 s Slow PPT
time ceiling and unconfirmed STAPM-time readback.

## Build and install

On Linux, install CMake, a C compiler, `pkg-config`, and the libpci development
files. On Arch/CachyOS the user-space packages are `cmake`, `base-devel`, and
`pciutils`. The recommended transport on a recent kernel is the separate
[amkillam/ryzen_smu](https://github.com/amkillam/ryzen_smu) out-of-tree module:
follow that project's install instructions, with headers matching your running
kernel when building the module. RyzenAdj does not install it. Check that
`/sys/kernel/ryzen_smu_drv/pm_table` and `smn` are available before using this
transport. Other transports have separate platform and access requirements.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
sudo cmake --install build
```

The Windows source is retained. To build it, supply your own matching
WinRing0 import library with `-DWINRING0_LIBRARY=<absolute-path-to-64-bit-import-library>`.
The external WinRing0 and InpOut runtime files are required for their
respective backends. They are excluded from this source release; Windows
runtime has not been validated for it.

## CLI

```sh
sudo /usr/local/bin/ryzenadj -i
sudo /usr/local/bin/ryzenadj --json -i
sudo /usr/local/bin/ryzenadj --json --slow-limit=20000
```

The last example requests 20 W. PPT arguments are in mW, time in seconds and
Tctl in °C. Run `ryzenadj --help` for the full interface. Legacy text mode
retains the success line for SMU acceptance; scripts should use the exit code
and JSON to distinguish acceptance from confirmed readback.

### Machine interface (JSON schema 1)

`-J` or `--json` emits one object on stdout; diagnostics are on stderr.
`-i` may be combined with it, including alongside settings. `--dump-table`
and `--help` are text-only and conflict with JSON. A usage or initialization
error still yields a JSON object when JSON was requested.

| Field | Semantics |
|---|---|
| `json_schema_version`, `library_version`, `process_id` | Schema number, base library version, and PID |
| `exit_code`, `error` | Process exit code and top-level usage/initialization error (`null` otherwise) |
| `cpu_family`, `bios_if_version`, `pm_table_version`, `pm_table_size` | CPU/SMU metadata, as available; version is hexadecimal text, size in bytes |
| `bios_if_api_rc` | BIOS Interface Version query result: `0` for success, a negative `ADJ_ERR_*` on failure, or `null` when unattempted. A failed query leaves `bios_if_version` at `null` and contributes to the process exit code. |
| `table_refresh` | `status`: `current`, `stale` (a prior valid snapshot exists), `unavailable`, or `not_requested`. `api_rc` gives the refresh result or `null` when not attempted. `schema_known` is boolean for a current table; otherwise `null`. |
| `telemetry`, `units` | Values keyed by name, with a parallel map of units. A missing field, unknown schema, or failed refresh yields `null`, never a cached value or a non-finite number. |
| `per_core`, `per_core_units` | Decoded slots on the known Hawk Point schema, with indices and units; `[]` if layout was not validated. This array is not a generic physical topology API. |
| `settings` | One result for each selected setting in application order: `name`, `parameter`, normalized `requested` and `unit`, `raw_requested` and `raw_unit`, `smu_response`, `api_rc`, `readback`, and `status`. Toggle commands have `requested: true` and no numeric unit/input. A missing readback is `null`. |

`--slow-limit=12555` is sent as `12555` mW and reported as `12.555` W.
For Curve Optimizer, the raw request is the unsigned representation of the
32-bit word, including for a negative input. Output after initialization
failure can list requested settings as `NOT_ATTEMPTED`.

See [SMU commands and exit codes](SMU_COMMANDS.md) for partial success and
verification semantics.

## Validation

See [Validation](VALIDATION.md) to run hardware-free tests and
[Research](RESEARCH.md) for hardware evidence. Release results are tracked
in [Release status](RELEASE-STATUS.md). The fork provides the RyzenAdj CLI
and library, with no bundled system power policy.

For API users, `get_bios_if_ver_checked()` reports the query error separately
from the version; the legacy `get_bios_if_ver()` still returns `0` if unknown.
The [PM table registry](validation/hawkpoint/pm-table-4c0009.json) records
the evidence behind known offsets for this laptop.
