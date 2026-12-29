"""Pack the supplied R7 bitmap for the OLED without changing its pixels."""
import argparse
import re
from pathlib import Path


def emit(source, destination):
    header = source.read_text()
    bitmap = re.search(r"nanofi_vu_bitmap\[512\]\s*=\s*\{([^}]+)\}", header)[1]
    rows = bytes(int(value.strip(), 16) for value in bitmap.split(",") if value.strip())
    if len(rows) != 512:
        raise ValueError("expected a 128×32 monochrome dial")
    pages = [
        sum(((rows[(page * 8 + bit) * 16 + x // 8] >> (7 - x % 8)) & 1) << bit
            for bit in range(8))
        for x in range(128) for page in range(4)
    ]
    # Move only the original polarity marks and replace the center lettering.
    def pixel(x, y, enabled):
        i, bit = 4 * x + y // 8, 1 << (y % 8)
        pages[i] = pages[i] | bit if enabled else pages[i] & ~bit

    for old, new, plus in ((4, 2, False), (57, 60, True), (68, 66, False), (121, 125, True)):
        for dx in (-1, 0, 1):
            pixel(old + dx, 17, False)
        if plus:
            for y in (16, 18):
                pixel(old, y, False)
        for dx in range(-2, 3):
            pixel(new + dx, 17, True)
        if plus:
            for y in range(15, 20):
                pixel(new, y, True)

    vu = ("##   ## ##   ##", "##   ## ##   ##", " ## ##  ##   ##",
          " ## ##  ##   ##", "  ###   #######", "  ###    ##### ")
    for y in range(25, 32):
        for x in range(56, 71):
            pixel(x, y, y >= 26 and vu[y - 26][x - 56] == "#")
    db_min = int(re.search(r"#define NANOFI_VU_DB_MIN_X2 \((-?\d+)\)", header)[1])
    db_max = int(re.search(r"#define NANOFI_VU_DB_MAX_X2 (-?\d+)", header)[1])
    # Post-EQ stereo power calibration at the R7 half-dB steps: 0 VU is a
    # -9 dBFS sine, 6 dB less sensitive than the first R7 calibration.
    powers = [round((1 << 31) * 10 ** ((db_x2 / 2 - 12) / 10))
              for db_x2 in range(db_min, db_max + 1)]
    blocks = ['/* Generated from the supplied nanoFi Needle VU R7 artwork. */\n']
    for declaration, values in (("u8 dial_face", pages), ("u32 meter_powers", powers)):
        blocks.append(f"static const {declaration}[] = {{\n")
        for start in range(0, len(values), 8):
            blocks.append("    " + ", ".join(map(str, values[start:start + 8])) + ",\n")
        blocks.append("};\n")
    destination.write_text("".join(blocks))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("header", type=Path)
    args = parser.parse_args()
    emit(args.source, args.header)
