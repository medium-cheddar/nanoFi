# Installing nanoFi RC-01

> RC-01 is undergoing final acceptance. The prebuilt installation procedure below applies when a matching approved release asset is published.

## Before you begin

- This release is intended for the **SNOWSKY Echo Nano**. It is based on the V3.0.0 firmware, not a different Echo model. Check the release notes for tested starting versions before upgrading; do not assume compatibility with every custom firmware.
- Charge the player, back up music and any important settings, and remove the microSD card. Do not proceed if internal storage is not mounting normally.
- Download the approved RC-01 package from the [nanoFi releases page](https://github.com/medium-cheddar/nanoFi/releases). Extract it. You do not need to build firmware yourself if the approved release includes a prebuilt image.
- Confirm the extracted image SHA-256 against that release's published checksum. Do not use a mismatched or incomplete file. The file name used in the tested updater path is `NANOV300.IMG`; use only the release's exact instructions.

## Install

1. Connect the Echo Nano to your computer using USB. Make sure the internal storage appears; do not copy the update to microSD.
2. Copy the approved extracted `NANOV300.IMG` into the **top level of the internal storage**. Do not leave multiple firmware update images there.
3. Safely eject the device, disconnect it and restart it normally. The update should begin automatically. Do not interrupt the update.
4. Open Settings → About after the restart. Confirm the software version and build shown in the release notes. A disappearing IMG alone does not confirm success.
5. With the player switched off, reinsert your microSD card. Refresh the music library if needed. Check normal playback and then try the shortcuts.

## Verify the checksum before copying

- macOS: `shasum -a 256 NANOV300.IMG`
- Linux: `sha256sum NANOV300.IMG`
- Windows PowerShell: `Get-FileHash .\NANOV300.IMG -Algorithm SHA256`

If the update is not detected, do not repeatedly flash different builds. Check that the file is extracted, its checksum and name match, the SD card is out, and the image is in the internal root. See [rollback and recovery](RECOVERY.md).

Reference: [FiiO's official Echo Nano V3.0.0 update instructions](https://fiio.com/newsinfo/1154991.html) and [Echo Nano firmware downloads](https://forum.fiio.com/note/showNoteContent.do?id=202605161533005115232).

## Development source builds

The source currently on this repository is a development snapshot (see [source provenance](../SOURCE.md)); it is not automatically identical to the RC-01 candidate.

The build needs a separately obtained, authorized stock Echo Nano V3.0.0 image, Python 3, GNU Make 4.3 or newer, and the ARM embedded GCC/binutils toolchain. Engineering builds used ARM GCC 16.2.0. On macOS, use GNU Make as `gmake`.

Validate the stock input using `gmake FW=/path/to/NANOV300.IMG check`. The default local build is `gmake FW=/path/to/NANOV300.IMG`. It writes `out/NANOV300.IMG` and uses the defaults documented in the Makefile. Opt-in feature switches are in the Makefile. To include Signature startup, supply a compatible, authorized local custom resource pack via `STARTUP_CUSTOM`. Stock firmware and the private alternate resource pack are not bundled.

The existing installer tooling in `tools/install_update.py` includes stock device identity, checksum and FAT32 placement checks. The native updater requires verified contiguous placement. Successful image staging does not establish recovery after a failed boot. See [known issues](KNOWN_ISSUES.md) for unresolved qualification.
