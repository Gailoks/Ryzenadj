# Release status — v0.2.0-hawkpoint

**Experimental Linux source release.** Hardware validation covers the AMD
Ryzen 7 260 in one ASUS Vivobook S14 M3407HA, with BIOS M3407HA.317 and
PM table `0x004C0009`.

| Gate | Result |
|---|---|
| Upstream, source audit and attribution | Base `44438e1` of FlyGoat/RyzenAdj. Reviewed the transport, API, parser, CLI, bindings and packaging changes. Inherited source notices retained. |
| Transport and CLI regressions | Complete snapshots, mailbox deadlines, input units/ranges, BIOS errors, family/layout checks and verified write results covered by offline tests. Legacy API and text acceptance messages retained; exit codes now distinguish failures. |
| Linux build matrix | 24/24 CTest suite executions: GCC and Clang, each in Release, Debug, and ASan + UBSan. Clang Static Analyzer reported no Linux findings. |
| Power telemetry | Confirmed the known Hawk Point fields. Slow PPT telemetry follows a first-order filter on two measurement sets; the full regulation policy is not identified. |
| 867 s Slow PPT time | SMU `OK`, readback 30 s, `MISMATCH`, exit 2. STAPM time is unconfirmed and reported as unavailable. |
| Fast PPT, Slow PPT and STAPM limits | Readbacks verified or reported as mismatches. Paired PPT changes were measured with external writers stopped; the writer and exact onset trigger remain unknown. A readback does not guarantee sustained enforcement. |
| Scope and distribution | The release tree is source-only. Power policy and host services are outside the fork. Historical upstream commits are unchanged. |
| Open compatibility limits | Other hardware, Windows execution, the direct PCI/memory backend, live AC/suspend/profile transitions, and sustained thermal ceilings are not qualified. See [known limitations](KNOWN_ISSUES.md). |
| Publication | Local tag and source archive; GitHub publication is left to the maintainer. Combined binary redistribution remains a separate review. |

See [Validation](VALIDATION.md) for regression coverage and driver
constraints, [Research](RESEARCH.md) for measured results and
reproduction commands, and [Notice](NOTICE.md) for licensing details.
