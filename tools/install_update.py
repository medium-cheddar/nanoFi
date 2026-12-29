#!/usr/bin/env python3
"""Stage and verify a nanoFi update on the Echo Nano's internal storage."""
import argparse, fcntl, hashlib, os, re, stat, struct, subprocess, sys, tempfile
from contextlib import contextmanager
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rknano_fw as fw
from install_nano_fat import NANO_BYTES, SNAPSHOT_SHA, require, validate_native
from install_nano_volume import NanoVolume, disk

NAME = "NANOV300.IMG"
MATCH = re.compile(r"NANOV\d{3}\.IMG$", re.I)


STAGE = "NANOV300.TMP"


def inspect_fat32(path, size, *, offset=0, name=NAME, volume_size=None):
    """Read a FAT32 partition, or a partition at a known byte offset in an image."""
    with Path(path).open("rb", buffering=0) as stream:
        return _inspect(stream, size, offset, name, volume_size)


def _inspect(stream, size, offset, name, volume_size, *, native=False, allow_missing=False, find_free_run=False):
    require(offset >= 0 and offset % 512 == 0 and 0 < size <= 0xffffffff, "invalid file bounds")
    require(name in (STAGE, NAME, None), "unexpected firmware name")
    short = name.replace(".", "").encode("ascii") if name else None
    available = volume_size or os.fstat(stream.fileno()).st_size - offset

    def read(start, length):
        require(start >= 0 and start + length <= available, "read outside partition")
        stream.seek(offset + start)
        data = stream.read(length)
        require(len(data) == length, "short partition read")
        return data

    boot = read(0, 512)
    def number(pos, width=4):
        return int.from_bytes(boot[pos:pos+width], "little")
    require(boot[510:] == b"\x55\xaa" and number(11, 2) == 512 and
            not (number(17, 2) or number(19, 2) or number(22, 2) or number(42, 2)),
            "expected a FAT32 partition with 512-byte sectors")
    sectors, copies, root = number(32), boot[16], number(44)
    spc, reserved, fat_len = boot[13], number(14, 2), number(36)
    require(0 < spc <= 128 and not spc & (spc - 1) and reserved and fat_len and
            copies == 2 and not number(40, 2) & 128, "invalid geometry or no mirrored FAT")
    first = reserved + copies * fat_len
    count = (sectors - first) // spc
    require(sectors * 512 <= available and 65525 <= count <= 0x0fffffee and
            fat_len * 128 >= count + 2, "invalid volume bounds or FAT capacity")
    cluster_bytes = spc * 512
    report = {}
    if native:
        require(available == NANO_BYTES, "invalid Nano partition length")
        report = validate_native(read, find_free_run=find_free_run)
        if find_free_run and report['free_run_clusters']:
            report['free_run_byte_offset'] = (first + (report['free_run_first_cluster'] - 2) * spc) * 512
    else:
        # Keep byte-for-byte consistency for ordinary FAT32 inspections.
        for i in range(0, fat_len, 128):
            n = min(128, fat_len - i) * 512
            require(read((reserved+i)*512, n) == read((reserved+fat_len+i)*512, n),
                    f"FAT mirrors disagree near FAT sector {i}")

    def pos(c):
        return (first + (c-2)*spc)*512

    def chain(c, limit):
        seen = set()
        block = -1
        while True:
            require(2 <= c < count+2, "free, bad, reserved or out-of-range cluster")
            require(c not in seen, "cluster cycle")
            require(len(seen) < limit, "chain longer than allowed")
            seen.add(c)
            yield c
            if block != c // 128:
                block = c // 128
                page = read((reserved + block)*512, 512)
            i = (c % 128)*4
            c = int.from_bytes(page[i:i+4], "little") & 0xfffffff
            if c >= 0xffffff8:
                return

    roots = list(chain(root, min(count, 65536)))
    found = []
    for c in roots:
        page = read(pos(c), cluster_bytes)
        for j in range(0, cluster_bytes, 32):
            rec = page[j:j+32]
            if rec[0] == 0:
                break
            if rec[0] == 0xe5 or rec[11] == 15:
                continue
            if rec[:11].upper() == short:
                require(not rec[11] & 0x18, "update is not a regular file")
                found.append((c, j, rec))
            elif re.fullmatch(rb"NANOV[0-9]{3}IMG", rec[:11], re.I):
                raise ValueError("competing firmware in FAT directory")
        else:
            continue
        break
    if not found and (allow_missing or name is None):
        return report
    require(len(found) == 1, "missing or duplicate firmware entry")
    entry, j, rec = found[0]
    require(int.from_bytes(rec[28:32], "little") == size, "directory size differs from source")
    start = int.from_bytes(rec[20:22], "little") << 16 | int.from_bytes(rec[26:28], "little")
    needed = (size + cluster_bytes - 1) // cluster_bytes
    clusters = list(chain(start, needed))
    require(len(clusters) == needed and set(roots).isdisjoint(clusters), "short or cross-linked chain")
    digest = hashlib.sha256()
    remaining = size
    extents = 0
    prev = None
    for c in clusters:
        if prev is None or c != prev + 1:
            extents += 1
        prev = c
        digest.update(read(pos(c), cluster_bytes)[:remaining])
        remaining -= min(remaining, cluster_bytes)
    return dict(extents=extents, first_cluster=start, root_cluster=root, entry_cluster=entry,
                entry_sector=(pos(entry)+j)//512, entry_byte=j % 512,
                cluster_bytes=cluster_bytes, sha256=digest.hexdigest(), **report)


def check_placement(report, expected):
    print("FAT32", report)
    if report["sha256"] != expected or report["extents"] != 1:
        raise SystemExit("STOP: checksum mismatch or fragmented update. Remain connected. Do not restart.")


def verified_file(volume, data, name):
    expected = [NAME] if name == NAME else []
    require([p.name.upper() for p in others(volume)] == expected, "conflicting updater filenames")
    target = volume / name
    digest = verify(target, data)
    return digest, target.lstat().st_ino


def audit_file(device, data, name, *, missing=False, find_free_run=False):
    with device.partition() as stream:
        report = _inspect(stream, len(data), 0, name, NANO_BYTES, native=True,
                          allow_missing=missing, find_free_run=find_free_run)
    if name is None:
        require(not others(device.volume), "firmware still present after attempted withdrawal")
        return None, report
    if missing and "sha256" not in report:
        require(not others(device.volume) and not os.path.lexists(device.volume / name),
                "destination changed after preflight")
        return None, report
    digest, inode = verified_file(device.volume, data, name)
    require(report["sha256"] == digest, "checksum mismatch between the mounted file and FAT readback")
    return inode, report


def audit(device, data, name, *, missing=False):
    inode, report = audit_file(device, data, name, missing=missing)
    if inode is not None:
        check_placement(report, report["sha256"])
    return inode


def withdraw(device, data, inode):
    """Move only the file this invocation published back to the ignored name."""
    try:
        device.ensure_mounted()
        volume = device.volume
        staged, published = volume / STAGE, volume / NAME
        current = published.lstat()
        require(stat.S_ISREG(current.st_mode) and current.st_ino == inode and inode and
                not os.path.lexists(staged), "cannot safely identify or withdraw the published file")
        published.rename(staged)
        audit(device, data, None)
        print("WITHDRAWN: verified no updater filename remains. The TMP was preserved.", file=sys.stderr)
    except (Exception, SystemExit, KeyboardInterrupt) as exc:
        print(f"WITHDRAWAL UNVERIFIED: {exc}. Remain connected. Do not eject or restart.", file=sys.stderr)


@contextmanager
def volume_lock(device):
    # A per-user host lock prevents concurrent invocations for the same USB disk.
    lock = Path(tempfile.gettempdir()) / f"nanofi-update-{device.identity[0]}.lock"
    fd = os.open(lock, os.O_CREAT | os.O_NOFOLLOW | os.O_RDWR, 0o600)
    with os.fdopen(fd, "rb") as stream:
        fcntl.flock(stream, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def request_volume_allocation(stream, offset, size):
    # Darwin sys/fcntl.h. UserFS may ignore the placement flags even on success.
    # The unmounted FAT readback is the only placement result we accept.
    request = struct.pack("@Iiqqq", 0x02 | 0x04, 4, offset, size, 0)
    try:
        result = fcntl.fcntl(stream.fileno(), 42, request)
        print("Allocation request returned", struct.unpack("@Iiqqq", result)[-1], "bytes. Checking the FAT.")
    except OSError as exc:
        print(f"Allocation request unavailable ({exc}). Writing the verified bytes once.")


def rewrite_verified_stage(device, data, inode, offset):
    device.check(mounted=True)
    path = device.volume / STAGE
    fd = os.open(path, os.O_RDWR | os.O_NOFOLLOW)
    with os.fdopen(fd, "r+b") as stream:
        before = os.fstat(fd)
        require(stat.S_ISREG(before.st_mode) and before.st_ino == inode and inode and
                before.st_size == len(data), "TMP changed before replacement")
        require(stream_sha256(stream) == hashlib.sha256(data).hexdigest(), "TMP checksum changed before replacement")
        require(not others(device.volume) and os.path.samestat(before, path.lstat()),
                "TMP identity or updater filenames changed before replacement")
        stream.seek(0)
        os.ftruncate(fd, 0)
        request_volume_allocation(stream, offset, len(data))
        require(stream.write(data) == len(data), "short replacement write to TMP")
        stream.flush()
        os.ftruncate(fd, len(data))
        os.fsync(fd)


def restage_verified(device, data):
    """Reallocate only an existing, fully verified TMP. Never publish or eject."""
    with volume_lock(device):
        device.check(mounted=True)
        require(not others(device.volume), "competing firmware filename already present")
        inode, before = audit_file(device, data, STAGE, find_free_run=True)
        print("Before FAT32", before)
        if before["extents"] == 1:
            return
        need = (len(data) + before["cluster_bytes"] - 1) // before["cluster_bytes"]
        require(before["free_run_clusters"] >= need,
                f"largest run free in both FATs is {before['free_run_clusters']} clusters, need {need}. TMP preserved")
        print(f"Reallocating verified TMP once. Requesting {need} clusters at "
              f"cluster {before['free_run_first_cluster']}.")
        rewrite_verified_stage(device, data, inode, before["free_run_byte_offset"])
        _, after = audit_file(device, data, STAGE)
        print("After FAT32", after)
        require(after["extents"] == 1,
                f"single replacement still has {after['extents']} extents. Verified TMP retained")


def install_verified(device, data):
    volume = device.volume
    digest = hashlib.sha256(data).hexdigest()
    with volume_lock(device):
        device.check(mounted=True)
        require(not others(volume), "competing firmware filename already present")
        inode = audit(device, data, STAGE, missing=True)
        if inode is None:
            device.check(mounted=True)
            require(not others(volume), "a pending firmware appeared before staging")
            write(volume, data, STAGE)
            inode = audit(device, data, STAGE)
        else:
            print("Reusing the verified contiguous NANOV300.TMP.")
        published = False
        try:
            device.check(mounted=True)
            _, current_inode = verified_file(volume, data, STAGE)
            require(current_inode == inode and inode, "staged file changed before publication")
            # FAT does not support exclusive rename on the tested macOS driver.
            # Require exclusive use of the volume and recheck at the rename boundary.
            require(not os.path.lexists(volume / NAME), "an updater filename appeared before publication")
            published = True
            (volume / STAGE).rename(volume / NAME)
            digest, final_inode = verified_file(volume, data, NAME)
            require(final_inode == inode, "file identity changed during publication")
            require(audit(device, data, NAME) == inode, "published file identity changed after remount")
            device.check(mounted=True)
            disk("eject", device.node)
        except (Exception, SystemExit, KeyboardInterrupt):
            if published:
                withdraw(device, data, inode)
            raise
    return digest



def check_image(path):
    data = path.read_bytes()
    try:
        im = fw.load(str(path))
        good = data == im.d and im.header_copy_ok() and im.crc_stored() == im.crc_calc()
        length = im.fw_len + 0x200
    except Exception as error:
        raise SystemExit(f"REFUSED: {path.name} is not a complete image ({error})")
    if not good:
        raise SystemExit(f"REFUSED: {path.name} has a bad header or CRC")
    if len(data) < length:
        raise SystemExit(f"REFUSED: {path.name} is truncated")
    return data


def others(volume):
    return sorted(p for p in volume.iterdir() if MATCH.match(p.name))


def write(volume, data, name=NAME):
    target = volume / name
    with open(target, "xb") as out:
        out.write(data)
        out.flush()
        os.fsync(out.fileno())
        if hasattr(fcntl, "F_FULLFSYNC"):
            try:
                fcntl.fcntl(out.fileno(), fcntl.F_FULLFSYNC)
            except OSError:
                pass  # not supported by every file system; the remount check decides
    return target


def stream_sha256(stream):
    digest = hashlib.sha256()
    for block in iter(lambda: stream.read(1 << 20), b""):
        digest.update(block)
    return digest.hexdigest()


def verify(target, data):
    expected = target.lstat()
    if not stat.S_ISREG(expected.st_mode) or expected.st_size != len(data):
        raise SystemExit("STOP: unexpected file type or length. Remain connected. Do not restart.")
    want = hashlib.sha256(data).hexdigest()
    with open(target, "rb", opener=lambda path, flags: os.open(path, flags | os.O_NOFOLLOW)) as stream:
        require(os.fstat(stream.fileno()) == expected, "destination file changed before readback")
        got = stream_sha256(stream)
    if want != got:
        raise SystemExit(f"STOP: destination SHA-256 differs ({got[:12]}, expected {want[:12]}). "
                         "Remain connected. Do not restart.")
    return got


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("image", type=Path)
    ap.add_argument("volume", type=Path)
    ap.add_argument("--sha256", help="published image SHA-256, required for installation")
    ap.add_argument("--inspect", action="store_true", help="inspect an offline partition image")
    ap.add_argument("--restage", action="store_true",
                    help="make one placement attempt on a verified existing TMP, without publishing or ejecting")
    ap.add_argument("--staged", action="store_true", help="inspect NANOV300.TMP instead of NANOV300.IMG")
    ap.add_argument("--captured-nano", action="store_true", help="examine the exact known E15 partition snapshot")
    ap.add_argument("--clean", action="store_true", help=argparse.SUPPRESS)
    ap.add_argument("--no-eject", action="store_true", help=argparse.SUPPRESS)
    a = ap.parse_args(argv)
    data = check_image(a.image)
    sha = hashlib.sha256(data).hexdigest()
    if a.sha256 and sha != a.sha256.lower():
        raise SystemExit("REFUSED: source image differs from the published SHA-256")
    try:
        if a.inspect:
            require(not a.clean and not a.no_eject and not a.restage and a.volume.is_file(), "inspect a regular partition image only")
            if a.captured_nano:
                with a.volume.open("rb") as stream:
                    require(stream_sha256(stream) == SNAPSHOT_SHA,
                            "partition image is not the verified E15 capture")
                    report = _inspect(stream, len(data), 0, STAGE if a.staged else NAME, NANO_BYTES, native=True)
            else:
                report = inspect_fat32(a.volume, len(data), name=STAGE if a.staged else NAME)
            check_placement(report, sha)
            return
        require(not a.captured_nano and not a.staged, "capture options require --inspect")
        if a.no_eject:
            require(not a.restage, "restage requires the verified Nano workflow")
            # Existing tests use disposable directories on the host TMP filesystem.
            test_root = Path(tempfile.gettempdir()).resolve()
            directory = a.volume.resolve()
            require(test_root in directory.parents and all(
                not parent.is_mount() for parent in (directory, *directory.parents)
                if test_root in parent.parents), "copy-only test mode requires a host scratch directory")
            old = others(directory)
            require(not old or a.clean, "conflicting test firmware filename")
            for entry in old:
                entry.unlink()
            digest = verify(write(directory, data), data)
            print(f"Copy test only. Placement unverified. SHA-256 {digest}")
            return
        require(not a.clean and a.sha256, "a published SHA-256 is required and live cleanup is disabled")
        device = NanoVolume(a.volume)
        if a.restage:
            restage_verified(device, data)
            print(f"STAGED {STAGE} {len(data)} bytes sha256 {sha}, one extent")
            return
        digest = install_verified(device, data)
    except (OSError, ValueError, subprocess.CalledProcessError, KeyError, KeyboardInterrupt) as exc:
        if isinstance(exc, subprocess.CalledProcessError) and exc.stderr:
            detail = exc.stderr.decode(errors="replace").strip()
        else:
            detail = str(exc)
        raise SystemExit(f"STOP: {detail or 'interrupted'}. Remain connected. Do not eject or restart.") from exc
    print(f"OK NANOV300.IMG {len(data)} bytes sha256 {digest}")
    print("Verified one extent and matching final bytes after remount. Nano internal storage ejected successfully.")


if __name__ == "__main__":
    main()
