<div align="center">

# nanoFi for the Echo Nano

</div>

<p align="center"><a href="https://nanofi.pages.dev/"><img src="./branding/promo/readme/hero-rc01.gif" alt="nanoFi — Classic character. Modern fidelity. Animated RC-01 OLED feature showcase." width="800"></a></p>

<div align="center">

**Classic character. Modern fidelity.**

**[Download nanoFi RC-01](https://github.com/medium-cheddar/nanoFi/releases/tag/RC-01)** · [Explore the interactive OLED studio](https://nanofi.pages.dev/) · [Installation](docs/INSTALL.md) · [Changelog](docs/CHANGELOG.md) · [PEQ guide](docs/PEQ_GUIDE.md) · [Controls & shortcuts](docs/SHORTCUTS.md) · [Recovery](docs/RECOVERY.md)

[Sound](#sound-comes-first) · [Visualizers & startup](#make-it-yours) · [Power](#the-battery-has-better-things-to-do) · [Navigation](#less-waiting-more-listening) · [Roadmap](#roadmap)

</div>

## Why nanoFi?

I grew up with NES, Walkmans and MiniDiscs in the ’80s and ’90s, and I've never quite gotten over them. Buttons you can find without looking, tiny displays, and music that doesn't come with notifications.

I also love my IEMs. I wanted to carry my own tuning profiles, listen longer and get straight to my music.

Apparently, this is how a perfectly sensible $60 music player turns into a firmware project.

SNOWSKY gave the Echo Nano its character. With nanoFi, we want to carry that vision forward, bringing the same care to every detail of the listening experience as went into its industrial design — the sound, the graphics, the controls, and the battery efficiency it deserves.

Our ambition is simple: make the Echo Nano one of the finest retro-inspired music players you can carry.

## Sound comes first.

**Your IEMs. Your EQ.**

A little player with room for your own sound.

- **Drag-and-drop 10-band parametric EQ** with preamp.
- Export a compatible EQ preset from [Squiglink](https://squig.link/) or your preferred EQ tool, then copy the `.txt` (Equalizer APO format) or `.eqb` file into `/EQ/` on microSD. Choose your named preset on the player.
- Preset selection retained across restarts.
- Native Graphic EQ, Custom EQ and DAC filters.
- EQ Off for unaltered PCM on the tested paths.

PEQ supports stereo 16-bit and 24-bit WAV/FLAC at 44.1 and 48 kHz. Higher sample rates bypass PEQ. The published development source applies a new preset on the next compatible track. RC-01 adds live switching for compatible tracks; full physical qualification remains ongoing. Detailed settings are edited in the preset file. [PEQ guide](docs/PEQ_GUIDE.md).

## Make it yours.

<p align="center"><img src="./branding/promo/readme/meters.gif" alt="Level, Needle VU and Spectrum — native OLED artwork and representative playback states" width="760"></p>

- **Level:** stereo sample peaks, −40 to 0 dBFS, with peak hold.
- **Needle VU:** independent RMS meters, with 0 VU referenced to a −9 dBFS sine. A little nod to classic audio equipment.
- **Spectrum:** 12 bands driven by the decoded audio.
- **Track Info:** CD Quality, Lossless Audio and Hi-Res Audio badges; RC-01 also adds Lossy Audio metadata where available.
- **RC-01 Shortcuts:** hold Power for the INFO, PEQ and HOME guide. Press Previous, Next or Play while holding Power for the corresponding action. INFO requires a loaded track; ordinary navigation screens are supported in emulator testing.
- **Native lyrics:** matching timed `.lrc` sidecars beside music files; confirmed on the RC-01 test device.
- **Startup:** original nanoFi Signature, stock SnowSky and Off. The source includes a user-supplied custom asset slot.

<p align="center"><img src="./branding/promo/readme/audio-badges.png" alt="CD Quality, Lossless Audio and Hi-Res Audio — native Track Info and audio-quality badges" width="720"></p>


**Startup in motion**

<p align="center"><a href="https://nanofi.pages.dev/"><img src="https://nanofi.pages.dev/assets/startup-duo.gif" alt="Choose your startup — nanoFi and Walkman animation previews side by side" width="720"></a></p>

<p align="center"><a href="https://nanofi.pages.dev/">Explore the startup themes and interactive OLED studio</a></p>

Every pixel earns its place. No need to turn a beautiful little music player into a tiny smartphone.

## The battery has better things to do.

More music, less unnecessary work.

- Lower playback processor clocks inherited from NaniteCFW.
- CPU sleep between events, even with the display on.
- Reduced scroll-wheel polling and screen-off visualizer work.
- Efficient fixed-point filters that skip inactive bands.
- Fewer repeated microSD reads when navigating your music.


<p align="center"><img src="./branding/promo/readme/clock-targets.png" alt="Stock vs nanoFi decoder clock-table targets, EQ Off; not measured battery savings" width="760"></p>

Clock-table targets are inherited from NaniteCFW. Battery-runtime gains have yet to be measured.

## Less waiting. More listening.

A music player should spend its day playing music, not counting it.

nanoFi reduces repeated directory traversal when returning to a folder or choosing another song. The original folder navigation, library and playback controls remain familiar. Archived emulator runs show the clearest benefit when going Back or choosing another track in the same folder. First access to a new folder can still take longer.

## Roadmap

V1 is in development. RC-01 is our first public community prerelease. [Download RC-01](https://github.com/medium-cheddar/nanoFi/releases/tag/RC-01) for the prebuilt IMG and matching rollback. Boot and timed LRC lyrics were confirmed on hardware; full physical qualification continues.

### What we have

- [x] Drag-and-drop 10-band PEQ and persistent named presets
- [x] Native Graphic EQ and audio controls
- [x] Playback clock and idle optimizations
- [x] Level, Needle VU and Spectrum
- [x] Selectable startup themes and original audio quality badges
- [x] Reduced redundant folder traversal

### What we want

- [ ] **RC-01:** Complete physical validation of live PEQ switching and On/Off during compatible playback; selected emulator cases pass.
- [ ] Native high-resolution PEQ through 192 kHz where measured DSP capacity permits; adaptive clock scaling only within verified limits.
- [ ] Final physical validation of INFO / PEQ / HOME shortcuts across ordinary screens (Power + Previous / Next / Play). Track Info remains; expanded playback Stats is deferred.
- [ ] Controlled battery benchmarks with matched FLAC playlists, PEQ Off/On, and mixed-library real-world playback.
- [ ] RC1 physical validation, including album/shuffle integrity, refresh animation and audio-label typography.
- [ ] On-device PEQ adjustment
- [ ] **V1.1 target:** Direct Squiglink Device PEQ integration via WebHID — tune in your browser and sync to the Nano, using the existing ecosystem rather than a separate nanoFi editor. Device protocol compatibility remains to be verified.
- [ ] Full battery-runtime and charging measurements, including reliable percentage reporting
- [ ] Faster first play from a new folder
- [ ] Reliable shuffle, resume and gapless playback
- [ ] Settings and preset backup and restore
- [ ] User-created startup and shutdown animations, with an accessible authoring and import workflow
- [ ] Refined charging, USB and shutdown graphics
- [ ] Tape Transport and Warp Starfield visual modes
- [ ] Nostalgic Easter eggs
- [ ] Further code, navigation and power optimization

Some of the best things are still to come.

## Project details

Built for the **FiiO SNOWSKY Echo Nano**, using official firmware V3.0.0 and the NaniteCFW foundation. Development source and patch tooling are available now; [Download the prebuilt RC-01 package](https://github.com/medium-cheddar/nanoFi/releases/tag/RC-01); the public development source is an earlier snapshot.

[Build and installation](docs/INSTALL.md) · [Full roadmap](docs/ROADMAP.md) · [Known issues](docs/KNOWN_ISSUES.md) · [Source provenance](SOURCE.md)

## Thank you

To FiiO and SNOWSKY for giving us this charming little player. To Marek Pleskac and the [NaniteCFW](https://github.com/maaraneasi/nanitecfw) contributors for the foundation. To [NaniteCFW2](https://github.com/rcdri/nanitecfw2) for the emulator and research. Thanks also to RECHO and the wider Echo community.

[MIT license](LICENSE) · [Credits and artwork](docs/CREDITS.md)

<div align="center">

**Less distraction. More music.**

A little passion project by [medium_cheddar](https://medium-cheddar.pages.dev/).

A few nostalgic Easter eggs for those who grew up in the ’80s and ’90s.

**コナミコマンド** — *Konami Komando.*

**IYKYK.**

</div>
