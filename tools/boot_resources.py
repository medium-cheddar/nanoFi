"""Replace V3 startup and shutdown artwork in the stock OLED resource slots."""
import argparse
import struct
from pathlib import Path
from zipfile import ZipFile

from rknano_fw import load

WIDTH, HEIGHT, FRAMES = 128, 32, 27
FRAME_BYTES = WIDTH * HEIGHT // 8
THEMES = ("nanofi-signature", "walkman-retro")


def read_frames(archive, theme):
    with ZipFile(archive) as package:
        rows, pages = (
            package.read(f"{theme}/{name}")
            for name in ("frames-row-msb.bin", "frames-page-lsb.bin")
        )
    if len(rows) != FRAMES * FRAME_BYTES or len(pages) != len(rows):
        raise ValueError("Expected 27 frames of 512 bytes in both encodings")
    frames = []
    for start in range(0, len(rows), FRAME_BYTES):
        frame = rows[start:start + FRAME_BYTES]
        for y in range(HEIGHT):
            for x in range(WIDTH):
                row_pixel = frame[y * 16 + x // 8] >> (7 - x % 8) & 1
                page_pixel = pages[start + (y // 8) * WIDTH + x] >> (y % 8) & 1
                if row_pixel != page_pixel:
                    raise ValueError(f"Native encodings disagree at frame {len(frames)}, ({x}, {y})")
        frames.append(frame)
    return frames


def replace_slots(image, frames, sequence=False):
    section = next(item for item in image.sections if item["name"] == "images")
    base, length = section["offset"], section["length"]
    blob = image.d[base:base + length]
    if len(blob) != 963226 or blob[:14] != b"ROCK26IMAGERES":
        raise ValueError("Unrecognized V3 image resource section")
    count, = struct.unpack_from("<I", blob, 16)
    if count != 240:
        raise ValueError("Unrecognized V3 image resource count")
    entries = [struct.unpack_from("<4H2I", blob, 32 + index * 16) for index in range(count)]
    end = max(offset + size for *_, size, offset in entries)
    if end + count * 108 > len(blob):
        raise ValueError("Image resource names extend beyond section")
    names = [bytes(blob[end + index * 108:end + (index + 1) * 108]).split(b"\0", 1)[0]
             for index in range(count)]
    occupied = sorted((offset, offset + size) for *_, size, offset in entries)
    if occupied[0][0] < 32 + count * 16 or any(
        left[1] > right[0] for left, right in zip(occupied, occupied[1:])
    ):
        raise ValueError("Image resource payloads overlap")

    slot_names = [b"A_POWERON0_(0,0).BMP"] + [
        f"A_POWERON{index:02d}_(0,0).BMP".encode() for index in range(36)
    ]
    if sequence:
        # Slots 204–231 carry the stock boot draw and all 27 authored frames.
        boot = [frames[0], *frames]
        # Reverse the reveal into the disc and fade via ordered pixel coverage.
        shutdown = [frames[i] for i in (26, 22, 17, 10, 4)]
        order = ((0, 2), (3, 1))
        for index, coverage in ((3, 3), (2, 2), (1, 1)):
            masks = [sum(1 << (7 - bit) for bit in range(8)
                         if row[bit % 2] < coverage) for row in order]
            shutdown.append(bytes(value & masks[(offset // 16) % 2]
                                  for offset, value in enumerate(frames[index])))
        replacements = list(zip(slot_names, [frames[0], *boot, *shutdown]))
    else:
        replacements = [(name, frames[min(max(index - 1, 0), FRAMES - 1)])
                        for index, name in enumerate(slot_names)]
    replacements.append((b"A_POWEROFF0_(0.0).BMP", frames[-1]))
    for name, frame in replacements:
        if names.count(name) != 1:
            raise ValueError(f"Missing or duplicate resource slot {name!r}")
        w, h, x, y, size, offset = entries[names.index(name)]
        if (w, h, x, y, size) != (WIDTH, HEIGHT, 0, 0, WIDTH * HEIGHT * 2):
            raise ValueError(f"Unexpected image resource dimensions for {name!r}")
        # The stock OLED conversion treats black resource pixels as lit.
        image.d[base + offset:base + offset + size] = b"".join(
            b"\0\0" if byte & (1 << bit) else b"\xff\xff"
            for byte in frame for bit in range(7, -1, -1)
        )
    image.fix_crc()


def read_assets(image):
    section = next(item for item in image.sections if item["name"] == "images")
    start, length = section["offset"], section["length"]
    blob = image.d[start:start + length]
    if blob[:14] != b"ROCK26IMAGERES" or struct.unpack_from("<I", blob, 16)[0] != 240:
        raise ValueError("Expected the verified V3 image directory")
    entries = [struct.unpack_from("<4H2I", blob, 32 + i * 16) for i in range(240)]
    end = max(offset + size for *_, size, offset in entries)
    if end + 240 * 108 > length:
        raise ValueError("Invalid V3 resource names")
    assets = []
    for i, (*dimensions, size, offset) in enumerate(entries):
        if offset < 32 + 240 * 16 or offset + size > end:
            raise ValueError("Invalid V3 resource payload")
        assets.append((dimensions, bytes(blob[offset:offset + size]),
                       bytes(blob[end + i * 108:end + (i + 1) * 108])))
    return start, length, blob[:32], assets


def install_theme_directory(image, stock, custom_path, signature=None):
    # Pack exact RGB565 payloads by content. The native descriptor lookup
    # accepts the extra IDs; existing resources keep their original IDs.
    start, length, header, assets = read_assets(image)
    _, _, _, classic = read_assets(stock)
    assets.extend(classic[204:240])
    if custom_path is None:
        assets.extend(assets[204:232])
    else:
        custom = read_frames(custom_path, "walkman-retro")
        print(f"Third startup slot: approved Walkman Retro frames from {custom_path.name}")
        for i in (0, *range(FRAMES)):
            rgb = b"".join(
                b"\0\0" if byte & (1 << bit) else b"\xff\xff"
                for byte in custom[i] for bit in range(7, -1, -1)
            )
            asset = ((WIDTH, HEIGHT, 0, 0), rgb, f"NANOFI_CUSTOM_{i}.BMP".encode().ljust(108, b"\0"))
            assets.append(asset)
    if signature is not None:
        # Keep all 304 startup IDs and stock fallback logo unchanged.
        assets[1] = classic[1]
        blank = bytes(FRAME_BYTES)
        def shutdown(frames):
            if not frames:
                return [blank] * 10
            result = [frames[i] for i in (26, 24, 21, 18, 14, 9, 3)]
            order = ((0, 2), (3, 1))
            for frame, coverage in ((2, 3), (1, 1)):
                masks = [sum(1 << (7 - bit) for bit in range(8) if row[bit % 2] < coverage)
                         for row in order]
                result.append(bytes(value & masks[i // 16 % 2] for i, value in enumerate(frames[frame])))
            return [*result, blank]

        custom = read_frames(custom_path, "walkman-retro") if custom_path else signature
        for i, frame in enumerate([*shutdown(signature), *([blank] * 6), *shutdown(custom)], 304):
            rgb = b"".join(b"\0\0" if byte & (1 << bit) else b"\xff\xff"
                           for byte in frame for bit in range(7, -1, -1))
            assets.append(((WIDTH, HEIGHT, 0, 0), rgb, f"NANOFI_SHUTDOWN_{i}.BMP".encode().ljust(108, b"\0")))
    directory = bytearray(header)
    struct.pack_into("<I", directory, 16, len(assets))
    data_at = len(header) + 16 * len(assets)
    payload = bytearray()
    locations = {}
    for dimensions, rgb, _ in assets:
        if rgb not in locations:
            # Immutable RGB565 images often share blank top/bottom rows.
            # Share aligned identical rows only, retaining the original lengths.
            shared = min(len(payload), len(rgb)) // 256 * 256
            while shared and payload[-shared:] != rgb[:shared]:
                shared -= 256
            locations[rgb] = data_at + len(payload) - shared
            payload.extend(rgb[shared:])
        directory.extend(struct.pack("<4H2I", *dimensions, len(rgb), locations[rgb]))
    packed = directory + payload + b"".join(name for _, _, name in assets)
    if len(packed) > length:
        raise ValueError("Startup theme directory exceeds the V3 resource section")
    for index, (shape, pixels, _) in enumerate(assets):
        w, h, x, y, size, offset = struct.unpack_from("<4H2I", packed, 32 + 16 * index)
        if (w, h, x, y) != tuple(shape) or packed[offset:offset + size] != pixels:
            raise ValueError(f"Packed resource mismatch at slot {index}")
    print(f"Verified {len(assets)} native payloads, {length - len(packed)} bytes free")
    image.d[start:start + length] = packed.ljust(length, b"\0")
    image.fix_crc()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=Path)
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--theme", choices=THEMES, default=THEMES[0])
    parser.add_argument("--sequence", action="store_true", help="Use the matching boot and shutdown firmware hooks")
    parser.add_argument("--classic", type=Path, help="Use the unmodified V3 image for Classic")
    parser.add_argument("--custom", type=Path, help="Optional authored 128×32 startup package")
    args = parser.parse_args()
    image = load(args.firmware)
    if image.crc_calc() != image.crc_stored() or not image.header_copy_ok():
        parser.error("Source firmware failed CRC or header validation")
    signature = read_frames(args.archive, args.theme)
    replace_slots(image, signature, args.sequence)
    if args.classic:
        stock = load(args.classic)
        if not stock.header_copy_ok() or stock.crc_stored() != stock.crc_calc():
            parser.error("Classic source firmware failed CRC or header validation")
        install_theme_directory(image, stock, args.custom, signature if args.sequence else None)
    with args.output.open("xb") as output:
        output.write(image.d)


if __name__ == "__main__":
    main()
