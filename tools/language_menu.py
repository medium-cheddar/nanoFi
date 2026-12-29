"""Add a recovery marker to both V3.0.0 language selectors without changing existing glyphs."""
import argparse
from pathlib import Path
import struct

from rknano_fw import LANG_HDR, LANG_SLOT, LANGS, load

MENUS = (0x146, 0x193)
ENDONYMS = (
    "简体中文", "繁體中文", "English", "日本語", "한국어", "Français", "Deutsch",
    "Italiano", "Español", "Português", "Русский", "Svenska", "ภาษาไทย", "Polski",
    "Dansk", "Nederlands", "Ελληνικά", "Číština", "Türkçe", "עברית", "\ue004\ue005",
)
SHORT_LABEL = {"zh-cn": "语言", "zh-tw": "語言", "fr": "Langue", "it": "Lingua", "es": "Idioma"}
GLOBE = 0xE000
COMPACT_LANGUAGE = "\ue001\ue002\ue003"
# The stock renderer does not join Arabic or reorder this menu row. These
# monochrome words were shaped offline with Pango using Geeza Pro at 11 px.
ARABIC_ENDONYM_ROWS = (
    0x1C00010, 0x11, 0x11, 0x400011, 0x408391,
    0x1C48991, 0x7F8FF1, 0x3F8670, 0x800, 0x1D7000,
)
ARABIC_LABEL_ROWS = (0x701, 0x01, 0x11, 0x101, 0x139, 0x719, 0x1FF, 0x87)
SMALL_LETTERS = {
    "L": (4, 4, 4, 4, 7),
    "a": (0, 3, 5, 7, 5),
    "n": (0, 6, 5, 5, 5),
    "g": (0, 3, 5, 3, 1, 6),
    "u": (0, 5, 5, 5, 3),
    "e": (0, 7, 6, 4, 7),
}
# Earth silhouette: the Americas taper on the left, with Eurasia on the right.
GLOBE_ROWS = tuple(int(row.replace(".", "0").replace("#", "1"), 2) for row in (
    "...#####...",
    "..#.....#..",
    ".#####...#.",
    "#.####.####",
    "#..##...###",
    "#...###...#",
    "#...##....#",
    "#...##....#",
    ".#..#....#.",
    "..#.....#..",
    "...#####...",
))
FONTS = (("font_a", 32, 24, 1), ("font_b", 33, 32, 3))


def text(image, language, record):
    start = image.lang_text(language, record)
    return image.d[start:start + LANG_SLOT - LANG_HDR].decode("utf-16le").split("\0", 1)[0]


def compact_rows(letters):
    return tuple(sum((SMALL_LETTERS[ch][y] if y < len(SMALL_LETTERS[ch]) else 0)
                     << (4 * (len(letters) - i) - 3) for i, ch in enumerate(letters))
                 for y in range(6))


def patch(image):
    for font, stride, metrics, top in FONTS:
        section = next(s for s in image.sections if s["name"] == font)
        offset = section["offset"]
        if image.d[offset + ord("L") * stride + metrics] < 0x80:
            raise ValueError(f"{font} has an unexpected glyph layout")
        patterns = [(GLOBE_ROWS, 11, 14, top)]
        patterns.extend((compact_rows(part), 4 * len(part), 4 * len(part), top + 2)
                        for part in ("Lan", "gua", "ge"))
        patterns.extend((
            (tuple(row >> 12 for row in ARABIC_ENDONYM_ROWS), 13, 13, top),
            (tuple(row & 0xFFF for row in ARABIC_ENDONYM_ROWS), 12, 12, top),
            (ARABIC_LABEL_ROWS, 11, 12, top + 1),
        ))
        for index, (rows, width, advance, y) in enumerate(patterns):
            address = offset + (GLOBE + index) * stride
            if address + stride > offset + section["length"] or any(image.d[address:address + stride]):
                raise ValueError(f"{font} reserved language glyph slot is not empty")
            glyph = bytearray(stride)
            for row, value in enumerate(rows, y):
                struct.pack_into(">H", glyph, row * 2, value << (16 - width))
            glyph[metrics] = 0x80 | advance
            image.d[address:address + stride] = glyph

    small_font = next(s for s in image.sections if s["name"] == "font_a")["offset"]
    for menu in MENUS:
        for language, code in enumerate(LANGS):
            slot = image.lang_text(language, menu) - LANG_HDR
            count, = struct.unpack_from("<H", image.d, slot + 14)
            if count != len(ENDONYMS):
                raise ValueError("Unexpected V3 language count")
            children = struct.unpack_from(f"<{count}H", image.d, slot + 16)
            if children != tuple(range(menu + 1, menu + count + 1)):
                raise ValueError("Unexpected V3 language order")
            localized = SHORT_LABEL.get(code, text(image, language, menu))
            if code == "ar":
                localized = "\ue006"
            suffix = f" {localized}" if localized != "Language" else ""
            label = chr(GLOBE) + "Language" + suffix
            if sum(image.d[small_font + ord(c) * 32 + 24] & 0x7F for c in label) > 76:
                label = chr(GLOBE) + COMPACT_LANGUAGE + suffix
            labels = ((menu, label), *zip(children, ENDONYMS))
            for record, label in labels:
                for font, stride, metrics, _ in FONTS:
                    section = next(s for s in image.sections if s["name"] == font)
                    offset = section["offset"]
                    widths = [image.d[offset + ord(c) * stride + metrics] for c in label]
                    if any(w < 0x80 for w in widths):
                        raise ValueError(f"Glyph missing in {font}: {label!r}")
                    if font == "font_a" and sum(w & 0x7F for w in widths) > 88:
                        raise ValueError(f"Label exceeds menu width in {font}: {label!r}")
                image.patch_lang(language, record, (label + "\0").encode("utf-16le"))
    # Use a dedicated narrow blank for this label only. The native fallback
    # width of an ASCII space otherwise clips the final o on the 88 px row.
    english = LANGS.index("en")
    format_disk = 0x15F
    if text(image, english, format_disk) == "Format Echo Nano":
        blank = 0xE007
        label = "Format Echo Nano".replace(" ", chr(blank))
        for font, stride, metrics, _ in FONTS:
            section = next(s for s in image.sections if s["name"] == font)
            offset = section["offset"]
            at = offset + blank * stride
            if at + stride > offset + section["length"] or any(image.d[at:at + stride]):
                raise ValueError(f"{font} reserved format spacing glyph is not empty")
            image.d[at + metrics] = 0x80 | (2 if font == "font_a" else 3)
            if font == "font_a":
                width = sum(image.d[offset + ord(ch) * stride + metrics] & 0x7F for ch in label)
                if width > 88:
                    raise ValueError(f"Format Echo Nano exceeds the menu width: {width} px")
        image.patch_lang(english, format_disk, (label + "\0").encode("utf-16le"))
    image.fix_crc()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    image = load(args.firmware)
    if not image.header_copy_ok() or image.crc_stored() != image.crc_calc():
        parser.error("Source firmware failed CRC or header validation")
    patch(image)
    with args.output.open("xb") as file:
        file.write(image.d)


if __name__ == "__main__":
    main()
