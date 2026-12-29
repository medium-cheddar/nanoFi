"""Compile bounded 44.1/48 kHz biquad profiles."""
import json
import math
import sys
from pathlib import Path

SCALE = 1 << 28
GAIN_FILTERS = ("PK", "LS", "HS")
SHAPE_FILTERS = ("LP", "HP", "BP", "NO", "AP")


DEFAULT_PROFILE = Path(__file__).with_name("peq_profile.json")


def compile_profile(path=DEFAULT_PROFILE):
    return compile_data(json.loads(path.read_text()))


def compile_data(profile):
    rate = profile.get("sample_rate", 44100)
    if rate not in (44100, 48000):
        raise ValueError("Profile rate must be 44100 or 48000")
    if profile.get("sample_bits", 16) not in (16, 24) or type(profile.get("flac", False)) is not bool:
        raise ValueError("Profile requires 16/24 sample bits and a boolean FLAC option")
    if not -24 <= profile["preamp_db"] <= 12 or len(profile["bands"]) > 15:
        raise ValueError("Invalid preamp or more than fifteen bands")
    rows = []
    for band in profile["bands"]:
        kind, *values = band if len(band) == 4 else ["PK", *band]
        frequency, gain, q = values
        if kind not in GAIN_FILTERS + SHAPE_FILTERS:
            raise ValueError("Unsupported filter type")
        if not (20 <= frequency <= 20000 and -12 <= gain <= 12 and 0.3 <= q <= 10):
            raise ValueError("Band must be 20–20000 Hz, ±12 dB and Q 0.3–10")
        if kind in SHAPE_FILTERS and gain != 0:
            raise ValueError(f"{kind} has no adjustable gain")
        if kind in GAIN_FILTERS and gain == 0:
            continue
        w = math.tau * frequency / rate
        alpha = math.sin(w) / (2 * q)
        a = 10 ** (gain / 40)
        c = math.cos(w)
        beta = 2 * math.sqrt(a) * alpha
        plus, minus = a + 1, a - 1
        if kind == "PK":
            a0 = 1 + alpha / a
            terms = (1 + alpha * a, -2*c, 1 - alpha * a, 2*c, alpha / a - 1)
        elif kind == "LS":
            a0 = plus + minus*c + beta
            terms = (a*(plus - minus*c + beta), 2*a*(minus - plus*c),
                     a*(plus - minus*c - beta), 2*(minus + plus*c), -(plus + minus*c - beta))
        elif kind == "HS":
            a0 = plus - minus*c + beta
            terms = (a*(plus + minus*c + beta), -2*a*(minus + plus*c),
                     a*(plus + minus*c - beta), -2*(minus - plus*c), -(plus - minus*c - beta))
        else:
            a0 = 1 + alpha
            numerator = {
                "LP": ((1-c)/2, 1-c, (1-c)/2),
                "HP": ((1+c)/2, -1-c, (1+c)/2),
                "BP": (alpha, 0, -alpha),
                "NO": (1, -2*c, 1),
                "AP": (1-alpha, -2*c, 1+alpha),
            }[kind]
            terms = (*numerator, 2*c, alpha - 1)
        row = tuple(round(SCALE * term / a0) for term in terms)
        _, _, _, a1, a2 = row
        if (any(not -(1 << 31) <= term < (1 << 31) for term in row)
                or abs(a2) >= SCALE or SCALE - a1 - a2 <= 0 or SCALE + a1 - a2 <= 0):
            raise ValueError("Quantized filter is out of range or unstable")
        rows.append(row)
    return rate, round(SCALE * 10 ** (profile["preamp_db"] / 20)), rows


def load_profile(path=DEFAULT_PROFILE):
    return compile_profile(path)[1:]


if __name__ == "__main__":
    args = sys.argv[1:]
    runtime = "--runtime" in args
    paths = [arg for arg in args if arg != "--runtime"]
    profile = json.loads((Path(paths[0]) if paths else DEFAULT_PROFILE).read_text())
    rate, preamp, rows = compile_data(profile)
    print(f"#define PEQ_RATE {rate}")
    print(f"#define PEQ_BITS {profile.get('sample_bits', 16)}")
    print(f"#define PEQ_FLAC {int(profile.get('flac', False))}")
    print(f"#define PEQ_PREAMP {preamp}")
    print(f"#define PEQ_ACTIVE {len(rows)}")
    if rows:
        qualifier = "" if runtime else "const "
        print(f"static {qualifier}struct peq_band peq_bands[] = {{")
        for row in rows:
            print("    {" + ", ".join(map(str, row)) + "},")
        print("};")
