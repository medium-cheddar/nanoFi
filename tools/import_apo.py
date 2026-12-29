"""Convert a portable Equalizer APO text subset to a NanoPEQ build profile."""
import argparse
import json
from pathlib import Path
import re

from peq_profile import GAIN_FILTERS, compile_data

NUMBER = r"([+-]?(?:\d+(?:\.\d*)?|\.\d+))"
PREAMP = re.compile(rf"Preamp:\s*{NUMBER}\s*dB", re.IGNORECASE)
FILTER = re.compile(
    rf"Filter(?:\s+(\d+))?:\s*(ON|OFF)\s+(PK|LSC?|HSC?|LPQ?|HPQ?|BP|NO|AP)"
    rf"\s+Fc\s+{NUMBER}\s+Hz(?:\s+Gain\s+{NUMBER}\s+dB)?(?:\s+Q\s+{NUMBER})?", re.IGNORECASE
)


def convert(text, rate):
    preamp = None
    bands = []
    seen = set()
    for line_number, raw in enumerate(text.splitlines(), 1):
        line = raw.partition("#")[0].strip()
        if not line:
            continue
        match = PREAMP.fullmatch(line)
        if match and preamp is None:
            preamp = float(match[1])
            continue
        match = FILTER.fullmatch(line)
        if not match or (match[1] is not None and int(match[1]) in seen):
            raise ValueError(f"unsupported or duplicate directive at line {line_number}")
        index, enabled, kind, frequency, gain, q = match.groups()
        if index is not None:
            seen.add(int(index))
        if enabled.upper() == "OFF":
            continue
        kind = {"LPQ": "LP", "HPQ": "HP", "LSC": "LS", "HSC": "HS"}.get(kind.upper(), kind.upper())
        if q is None and kind in ("PK", "AP"):
            raise ValueError(f"missing Q at line {line_number}")
        if (gain is not None) != (kind in GAIN_FILTERS):
            raise ValueError(f"unexpected or missing gain at line {line_number}")
        bands.append([kind, float(frequency), float(gain) if gain is not None else 0,
                      float(q) if q is not None else 2**-0.5])
    profile = dict(sample_rate=rate, preamp_db=preamp if preamp is not None else 0, bands=bands)
    compile_data(profile)
    return profile


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--rate", type=int, choices=(44100, 48000), default=44100)
    args = parser.parse_args()
    try:
        print(json.dumps(convert(args.file.read_text(encoding="utf-8-sig"), args.rate), indent=2))
    except ValueError as error:
        parser.error(str(error))
