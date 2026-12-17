# Known limitations

- **Firmware behavior:** This fork has verified PM readback on one laptop.
  An acknowledged STAPM request can read back differently; the responsible
  policy is unknown. A Slow PPT time request of 867 s was acknowledged
  but read back as 30 s. Other firmware is unverified.
- **Unavailable telemetry:** No confirmed STAPM-time or CCLK
  setpoint/busy fields on `0x004C0009`. Per-core clock readings are SMU
  averages; the eight table slots on this laptop are physical-core slots,
  not sixteen logical CPUs.
- **Linux concurrency:** The supported sysfs transport uses a nonblocking
  advisory lock shared by cooperating RyzenAdj processes during access.
  Other tools, kernel clients, and alternate transports are outside that
  guarantee. See [Validation](VALIDATION.md).
- **A timeout is not a rollback:** A response timeout does not prove a
  write had no effect. RyzenAdj does not replay a timed-out setter.
- **Stale snapshots:** Linux sysfs is not an atomic user-space snapshot API.
  RyzenAdj rejects incomplete reads and delays reads to account for the
  tested driver's cache. The driver does not attach a firmware generation
  identifier to a read.
- **Direct PCI and Windows:** The legacy direct transports are unverified
  on this release. Direct Linux `/dev/mem` access depends on kernel policy
  and a mappable table address. Win32 driver availability and runtime
  behavior depend on external components.
