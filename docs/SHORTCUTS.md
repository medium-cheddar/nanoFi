# Controls & shortcuts

[![nanoFi RC-01 controls guide](../branding/promo/readme/rc01-controls-guide.png)](../branding/promo/readme/rc01-controls-guide.png)

[Open the full controls guide and text version on the website](https://nanofi.pages.dev/guide/).

Hold Power briefly to display the shortcut guide. Release it to return to your normal screen. With Combo Mode enabled in System Settings:

| Hold Power, then press | Action |
| --- | --- |
| Previous | **INFO** — opens Track Info for a loaded track. |
| Next | **PEQ** — opens the named preset picker in supported contexts. |
| Play | **HOME** — returns to the Home screen. |

INFO works through supported ordinary navigation screens with a loaded playing or paused track; there is no track information to show before a track is loaded. The Home, Files, normal Settings, About, Music Support, Now Playing and PEQ guide paths are covered by emulator checks. Full physical shortcut qualification remains ongoing. The shortcut guide should give way to native notices, lock and sleep. Do not expect shortcuts inside USB, loading or protected modal dialogs.

Use the normal Back action to leave the shortcut destination. Returning from Track Info opened from About currently returns to the Settings list rather than reopening About itself.

See the [PEQ guide](PEQ_GUIDE.md) for importing presets and supported formats.

## Lyrics

During playback, double-press Next to cycle through the available displays. Native synced lyrics use a separate timed `.lrc` file beside its audio file (for example, `Track 01.flac` and `Track 01.lrc`). The base names must match exactly; use UTF-8 or ANSI, not UTF-16. Embedded lyrics alone are not a documented substitute. See [FiiO’s official Echo Nano FAQ](https://www.fiio.com/newsinfo/1132454.html).

Timed `.lrc` lyrics were confirmed on the RC-01 test device. If lyrics are missing, check the filename and encoding and refresh the library.
