# Rollback and recovery

> RC-01 recovery instructions — final physical rollback and recovery eligibility must be confirmed. This is not a guarantee against a failed update.

## If the Nano still boots and mounts its internal storage

1. Back up anything important; remove the microSD card and charge the player.
2. Check the approved release's **matching stock rollback** instructions and published SHA-256. The tested updater compares firmware dates; simply downloading an older stock image may not be sufficient to roll back a newer custom build. Do not try random images or alter dates yourself.
3. Extract and verify the matching rollback image. Follow the same internal-root copy, safe eject and restart procedure in [Installation](INSTALL.md), using the exact approved rollback filename. Do not interrupt the update.
4. Verify About reports the expected stock software version after reboot. Reinsert the SD card only when the player is off.

## If the update fails

- If the device boots but an update is not detected, recheck the exact filename, matching checksum, SD removal, and the internal storage root. Stop if the internal storage reports an error.
- If the screen is frozen, avoid repeated updates. Try the manufacturer's documented restart procedure for your device. If it does not recover, contact FiiO/SNOWSKY support.
- If the device neither boots nor mounts its internal storage, normal IMG rollback is not a verified recovery path. Stop rather than attempting undocumented pin-short, format, or low-level loader procedures. Contact the manufacturer or an experienced repair service.

## When reporting an issue

Include the exact installed build, what you observed after reboot, whether internal storage mounts, whether a card was inserted, and the checksum of the image used. Avoid serial numbers, personal music, or other private information in public reports.

Reference: [FiiO's official firmware instructions](https://fiio.com/newsinfo/1154991.html) and [official firmware download thread](https://forum.fiio.com/note/showNoteContent.do?id=202605161533005115232).
