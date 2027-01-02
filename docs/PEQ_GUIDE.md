# PEQ guide

RC-01 is a community prerelease; full hardware qualification remains ongoing. These steps describe preset import in the release candidate; the published source is an earlier development snapshot.

1. Export a compatible Equalizer APO TXT preset from Squiglink or another compatible tool, or use a verified EQB preset.
2. Copy the file into the microSD card’s /EQ/ folder and choose its name on the Nano.
3. Start a compatible track. The selection is retained across restarts. Select Off to bypass PEQ.

RC-01 supports up to ten parametric bands with Q28 precision, eight filter types, a preset preamp and up to eight persistent named presets. Supported playback is stereo 16- or 24-bit WAV and FLAC at 44.1 or 48 kHz. Other rates bypass PEQ. A successful import does not establish that a track runs at a supported rate. Native Graphic EQ and its factory presets are retained. Graphic EQ and PEQ are mutually exclusive; selecting Off bypasses PEQ. Expanded high-rate EQ is not qualified.

RC-01 includes live preset-switching work for supported tracks. Until the final hardware check passes, do not assume that a change is applied immediately or that switching is glitch-free. Track Info indicates the active named PEQ preset when the name can be represented, PEQ ON, PEQ BYPASS, GEQ or EQ OFF as applicable.

When Shortcuts are enabled, Power + Next requests PEQ in supported native contexts. INFO (Power + Previous) opens Track Info for a loaded track from supported ordinary navigation screens, including Home and Settings, while playing or paused; HOME (Power + Play) uses the native return route. Dialogs, locked/dark screens, USB and loading states are not promised shortcut support. On-device adjustment and direct Squiglink Device PEQ over WebHID remain planned.

See [known issues](KNOWN_ISSUES.md) and the [roadmap](ROADMAP.md) for current verification and planned support.
