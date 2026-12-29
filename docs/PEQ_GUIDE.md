# PEQ guide

V1 is in development. These steps describe preset import in the engineering firmware.

1. Export a compatible Equalizer APO TXT preset from Squiglink or another compatible tool, or use a verified EQB preset.
2. Copy the file into the microSD card’s /EQ/ folder and choose its name on the Nano.
3. Start a compatible track. The selection is retained across restarts. Select Off to bypass PEQ.

The current engine uses up to ten bands and an adjustable preset preamp. Supported playback is stereo 16- or 24-bit WAV and FLAC at 44.1 or 48 kHz. Other rates bypass PEQ. Live switching, on-device adjustment and direct Squiglink Device PEQ over WebHID remain planned. A successful import does not establish that a track runs at a supported rate.

See [known issues](KNOWN_ISSUES.md) and the [roadmap](ROADMAP.md) for current verification and planned support.
