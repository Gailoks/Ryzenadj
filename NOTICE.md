# Source and licensing notes

- The source fork is based on [FlyGoat/RyzenAdj](https://github.com/FlyGoat/RyzenAdj)
  commit `44438e1`. `LICENSE` and the existing file headers are preserved.
  The corresponding GPL texts are supplied under `LICENSES/`; no inherited
  source was relicensed.
- `argparse.c` and `argparse.h` are inherited from RyzenAdj, derived from
  [cofyc/argparse](https://github.com/cofyc/argparse). See the file headers
  and `LICENSES/argparse-MIT.txt` for the original MIT notice.
- The fork's regression tests and analysis scripts were authored for
  this fork. The CSV files contain measurements collected on the test device.
- The external `ryzen_smu` driver was inspected for its sysfs and locking
  behavior. No driver source or firmware is shipped in this fork.
- Prebuilt WinRing0 and InpOut binaries are excluded from the release tree
  and archive. Historical upstream commits are unchanged. Their Windows
  redistribution terms and the inherited mixed license identifiers need
  separate review before publishing combined binary distributions.
