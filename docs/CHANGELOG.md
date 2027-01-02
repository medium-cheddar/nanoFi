# Development changelog

nanoFi V1 is in development. This page summarizes engineering builds; the [RC-01 prerelease](https://github.com/medium-cheddar/nanoFi/releases/tag/RC-01) is available. See the [RC-01 release notes](RC01_RELEASE_NOTES.md) for candidate features and qualification limits.

## RC-01 · January 1, 2027

- **Sound:** 10-band parametric EQ with preamp, eight filter types, up to eight persistent named TXT/EQB presets and live switching on supported 44.1/48 kHz WAV/FLAC tracks. Original Graphic EQ, factory presets and DAC filters retained.
- **Display:** wider four-bar battery gauge, dedicated Track Info with CD Quality, Lossless, Hi-Res and Lossy badges, Level, Needle VU, Spectrum, MD Stereo, native timed lyrics, eight brightness levels and Screen Rotate.
- **Personalization:** nanoFi, Walkman, SnowSky and Off startup themes.
- **Controls:** INFO / PEQ / HOME shortcut guide and actions in supported normal screens; INFO requires a loaded track. [Controls guide](https://nanofi.pages.dev/guide/).
- **Playback and power:** refined repeat folder playback and Shuffle All; lower clock targets, idle sleep and power-conscious processing. Battery runtime has not been benchmarked.
- **Qualification:** boot and timed lyrics confirmed on hardware; full physical PEQ, shortcut, battery, playback and recovery qualification remains open.

## Earlier development highlights

- **Sound:** 10-band Q28 PEQ, named TXT/EQB import, saved selection, supported dual-depth playback and exact Off comparisons.
- **Display:** stereo sample-peak Level, RMS Needle VU, frequency-driven Spectrum, startup themes and three editorial Track Info badges. Removed the engineering diagnostics line from normal Track Info.
- **Navigation:** retained the native browser and reduced redundant walks on Back and repeat selection. Cold folder and shuffle issues remain.
- **Storage and update:** added targeted SD/overlay safety checks and verified contiguous update staging. Nonboot recovery remains a separate open gate.

[Known issues](KNOWN_ISSUES.md) · [Roadmap](ROADMAP.md)
