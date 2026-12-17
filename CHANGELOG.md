# Changelog

## v0.2.0-hawkpoint — experimental source release

- Added a checked BIOS Interface Version query to the API and made
  query failures explicit in the CLI while preserving the legacy getter.
- Require a compatible CPU family for the `0x004C0009` decoder. Fail
  information requests for unknown layouts while exposing raw metadata;
  report output errors instead of silently succeeding.
- Corrected Win32 PM mapping ownership, cleanup and error handling by
  inspection. Revised the two Python examples to check each refresh;
  the adjustment example takes an explicit Fast PPT target.
- Added the machine-readable PM field registry, independent hardware
  traces and executable model comparisons. A direct 867 s request was
  acknowledged and read back as 30 s. The source of paired limit changes
  remains unidentified.
- Kept the release focused on the CLI, library and validation. The source
  tree no longer ships prebuilt Windows dependencies or power-policy services.

## v0.1.0-hawkpoint — experimental baseline

Based on FlyGoat/RyzenAdj `44438e1` (v0.19.0 lineage).

- Added JSON schema 1 with units, snapshot freshness, results for all
  settings and stable exit codes. Tightened unsigned parsing and kept
  signed and packed Curve Optimizer inputs.
- Fixed false power mismatches and made the CLI report command failures.
  Retained the text acceptance messages. Changed short or failed
  reads to reject the update in full; stale data cannot confirm a write.
- Bounded mailbox response waits, distinguished BUSY and timeouts, and
  added an advisory lock for cooperating Linux sysfs clients.
- Corrected Hawk Point slow-time and per-core fields on `0x004C0009`.
  Unconfirmed STAPM time remains unavailable. Regression coverage checks
  that `set_stapm_time` sends `0x18` without falling through to `0x4E`.
- Added real-CLI tests with simulated SMU transport, sysfs fault injection,
  and the GCC/Clang sanitizer matrix.
- Recorded anonymized hardware traces and compared onset models. A paired
  Fast/Slow PPT override was observed; its source remained unknown.
