"""Read-only FAT32 checks for the Nano's native internal format."""
from array import array
import hashlib
import sys

NANO_BYTES = 262111232
BOOT_SHA = "803a18e5eee176e91925a2e26b0159463ed8ffcf9f86feb3917228e09be32492"
SNAPSHOT_SHA = "a335d13a2c69a7e9823186080d9c480a4c00949f9b1563e723d4e3247bf224b4"
MASK = 0x0fffffff
END = 0x0ffffff8


def require(ok, detail):
    if not ok:
        raise ValueError(detail)


def runs(values):
    spans = []
    for value in values:
        if spans and spans[-1][1] == value - 1:
            spans[-1] = spans[-1][0], value
        else:
            spans.append((value, value))
    return spans


def validate_native(read, *, find_free_run=False):
    """Prove the primary allocation map, then permit only the observed stale run shape."""
    boot = read(0, 512)
    require(hashlib.sha256(boot).hexdigest() == BOOT_SHA and read(3072, 512) == boot,
            "native Nano boot sector or backup differs from the verified format")
    stop = 504018
    read_table = lambda sector: array("I", read(sector * 512, 3944 * 512))
    primary, secondary = read_table(32), read_table(3976)
    if sys.byteorder != "little":
        primary.byteswap()
        secondary.byteswap()
    require(primary[:2] == secondary[:2] == array("I", (END, MASK)),
            "FAT mirrors disagree on reserved entries or volume is dirty")
    require(primary[stop:] == secondary[stop:] and not any(primary[stop:]),
            "FAT mirrors disagree on padding or padding is allocated")
    for sector in (1, 7):
        info = read(sector * 512, 512)
        free = int.from_bytes(info[488:492], "little")
        hint = int.from_bytes(info[492:496], "little")
        require(info[:4] == b"RRaA" and info[484:488] == b"rrAa" and
                info[508:] == b"\0\0\x55\xaa" and (free == 0xffffffff or free <= stop - 2) and
                (hint == 0xffffffff or 2 <= hint < stop), "invalid native FAT32 FSInfo")

    stale = []
    free_start, free_length, longest_start, longest_length = 0, 0, 0, 0
    for cluster in range(2, stop):
        first, second = primary[cluster], secondary[cluster]
        # Ignore the non-address high nibble when decoding both tables.
        require((first ^ second) & ~MASK == 0, f"FAT mirrors disagree in reserved bits at {cluster}")
        first &= MASK
        second &= MASK
        require(first == 0 or 2 <= first < stop or END <= first <= MASK,
                f"invalid primary FAT entry {cluster}")
        if find_free_run:
            if first == second == 0:
                if not free_length:
                    free_start = cluster
                free_length += 1
                if free_length > longest_length:
                    longest_start, longest_length = free_start, free_length
            else:
                free_length = 0
        if first != second:
            sequential = second == cluster + 1 < stop and (primary[second] & MASK) == 0
            # The native updater clears the primary chain and leaves its last
            # secondary entry at all ones. Require a proven stale incoming link.
            terminal = (second == MASK and stale and stale[-1] == cluster - 1 and
                        (secondary[cluster - 1] & MASK) == cluster)
            require(first == 0 and (sequential or terminal),
                    f"FAT mirrors disagree on a live entry or invalid stale pointer at {cluster}")
            stale.append(cluster)

    # A single ownership map catches cycles and cross-links. Every allocated
    # primary cluster must be reachable, including files unrelated to the update.
    used = bytearray(stop)
    def claim(start, length=None):
        if length == 0:
            require(start == 0, "empty file has a cluster")
            return []
        clusters = []
        c = start
        while True:
            require(2 <= c < stop and primary[c] & MASK, "free, bad or out-of-range live cluster")
            require(not used[c], "cycle or cross-link in primary FAT")
            used[c] = 1
            clusters.append(c)
            if primary[c] & MASK >= END:
                break
            c = primary[c] & MASK
        require(length is None or len(clusters) == length, "file size and live chain length disagree")
        return clusters

    occupied = 0
    directories = [(2, None)]
    while directories:
        start, parent = directories.pop()
        clusters = claim(start)
        occupied += len(clusters)
        names = set()
        ended = False
        for c in clusters:
            if ended:
                break
            page = read((7920 + c - 2) * 512, 512)
            for pos in range(0, 512, 32):
                row = page[pos:pos+32]
                if row[0] == 0:
                    ended = True
                    break
                attr = row[11]
                if row[0] == 0xe5 or attr == 15:
                    continue
                name = row[:11].upper()
                require(name not in names and not attr & 0xc0, "duplicate or invalid live directory entry")
                names.add(name)
                length = int.from_bytes(row[28:32], "little")
                child = (int.from_bytes(row[20:22], "little") << 16 |
                         int.from_bytes(row[26:28], "little"))
                if name in (b".          ", b"..         "):
                    want = start if name[1] == 32 else parent
                    require(parent is not None and attr & 16 and not length and
                            (child == want or name[1] == 46 and parent == 2 and child == 0),
                            "invalid directory backlink")
                elif attr & 8:
                    require(parent is None and not attr & 16 and not child and not length,
                            "invalid volume label entry")
                elif attr & 16:
                    require(not length and 2 <= child < stop, "invalid subdirectory entry")
                    directories.append((child, start))
                else:
                    occupied += len(claim(child, (length + 511) // 512))
    require(occupied == sum(bool(entry & MASK) for entry in primary[2:stop]),
            "unreachable allocated clusters in primary FAT")
    report = dict(stale_second_fat_entries=len(stale), stale_second_fat_runs=runs(stale),
                differing_fat_sector_runs=runs(sorted({c // 128 for c in stale})),
                primary_allocated=occupied)
    if find_free_run:
        report.update(free_run_first_cluster=longest_start, free_run_clusters=longest_length)
    return report
