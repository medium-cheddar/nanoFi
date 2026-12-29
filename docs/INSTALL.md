# Build and installation notes

nanoFi V1 is in development. The project publishes source and patch tooling. A production firmware image and a hardware-verified nonboot recovery procedure are pending.

The build needs a separately obtained, authorized stock Echo Nano V3.0.0 image, Python 3, GNU Make 4.3 or newer, and the ARM embedded GCC/binutils toolchain. Engineering builds used ARM GCC 16.2.0. On macOS, use GNU Make as `gmake`.

Validate the stock input using `gmake FW=/path/to/NANOV300.IMG check`. The default local build is `gmake FW=/path/to/NANOV300.IMG`. It writes `out/NANOV300.IMG` and uses the defaults documented in the Makefile. Opt-in feature switches are in the Makefile. To include Signature startup, supply a compatible, authorized local custom resource pack via `STARTUP_CUSTOM`. Stock firmware and the private alternate resource pack are not bundled.

The existing installer tooling in `tools/install_update.py` includes stock device identity, checksum and FAT32 placement checks. The native updater requires verified contiguous placement. Successful image staging does not establish recovery after a failed boot. See [known issues](KNOWN_ISSUES.md) for unresolved qualification.
