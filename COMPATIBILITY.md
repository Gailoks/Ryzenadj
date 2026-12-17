# Compatibility

| Scope | Evidence |
|---|---|
| Ryzen 7 260 on ASUS Vivobook S14 M3407HA, PM table `0x004C0009` | Live Linux validation with `ryzen_smu`. The [field map](PM_TABLE_4C0009.md) covers the decoded subset. See [Research](RESEARCH.md) for power-control limits. |
| Other Hawk Point SKUs, BIOS releases or chassis | Not tested; table layout and policy are not assumed. |
| Phoenix, Dragon Range and other upstream families | Upstream routing and layouts are retained except for shared transport and error handling fixes. Selected legacy layouts are tested with simulated hardware. Live compatibility is unverified. |
| Unknown PM version or incompatible `0x004C0009` family | Information mode reports unsupported layout (exit 3). Raw metadata remains visible and JSON uses `null` for unknown fields. |
| Windows and direct memory/PCI access | Paths retained; Windows requires an external import library and drivers. Hardware validation used Linux with `ryzen_smu`. |

Family detection uses CPUID. Decoding depends on the PM table version,
size and field layout. The eight version-specific Hawk Point telemetry
slots are not a portable definition of CPU topology.
