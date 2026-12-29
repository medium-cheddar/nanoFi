"""Identify the Echo Nano USB internal partition and read it without write privileges."""
from contextlib import contextmanager
from pathlib import Path
import plistlib
import re
import subprocess
import tempfile
import time

from install_nano_fat import NANO_BYTES, require

# Device descriptors at file offsets 0x56114 and 0x571a8 in stock V3.0.0.
# Match the mass-storage tree, not the separately documented RockUSB bootloader ID.
USB_IDS = {(0x071b, 0x3209), (0x071b, 0x3203)}
DISK = "/usr/sbin/diskutil"
IOREG = "/usr/sbin/ioreg"
SUDO = "/usr/bin/sudo"


def disk(*args):
    return subprocess.run([DISK, *args], check=True, capture_output=True).stdout


def info(target):
    return plistlib.loads(disk("info", "-plist", str(target)))


def usb_registry():
    raw = subprocess.check_output([IOREG, "-a", "-l", "-r", "-c", "IOUSBHostDevice"])
    return plistlib.loads(raw)


def descendants(entry):
    yield entry
    for child in entry.get("IORegistryEntryChildren", []):
        yield from descendants(child)


class NanoVolume:
    def __init__(self, volume):
        self.volume = volume
        require(volume.is_absolute() and not volume.is_symlink() and volume.is_dir(),
                "supply the mounted Nano volume root")
        initial = info(volume)
        self.node = initial.get("DeviceNode", "")
        self.part = initial.get("DeviceIdentifier", "")
        self.whole = initial.get("ParentWholeDisk", "")
        require(re.fullmatch(r"disk[0-9]+", self.whole) and
                re.fullmatch(re.escape(self.whole) + r"s[0-9]+", self.part) and
                self.node == f"/dev/{self.part}", "expected a partition on a USB physical disk")
        self.identity = self.validate(initial, mounted=True)
        self.elevated = False

    def validate(self, current, *, mounted):
        # TotalSize can describe the mounted filesystem payload. IOKitSize
        # is the partition extent, also checked independently in IOMedia.
        require(current.get("DeviceNode") == self.node and current.get("ParentWholeDisk") == self.whole and
                current.get("DeviceIdentifier") == self.part and current.get("Internal") is False and
                current.get("BusProtocol") == "USB" and current.get("IOKitSize") == NANO_BYTES and
                current.get("DeviceBlockSize") == 512, "Nano partition identity or sector size changed")
        mount = current.get("MountPoint")
        if mounted:
            require(current.get("FilesystemType") == "msdos" and mount and
                    Path(mount) == self.volume and not self.volume.is_symlink(),
                    "Nano filesystem or mount point changed")
        else:
            require(not mount and current.get("FilesystemType", "msdos") == "msdos",
                    "Nano partition is still mounted or its filesystem changed")
        parent = info(self.whole)
        require(parent.get("DeviceIdentifier") == self.whole and parent.get("WholeDisk") is True and
                parent.get("Internal") is False and parent.get("BusProtocol") == "USB" and
                parent.get("VirtualOrPhysical") == "Physical", "Nano parent is not the expected physical USB disk")
        devices = {
            usb.get("IORegistryEntryID"): usb
            for root in usb_registry() for usb in descendants(root)
            if usb.get("IOObjectClass") == "IOUSBHostDevice"
            and (usb.get("idVendor"), usb.get("idProduct")) in USB_IDS
            and "".join(str(usb.get("USB Product Name", "")).upper().split()) == "ECHONANO"
        }
        require(len(devices) == 1, "cannot identify one Echo Nano USB device")
        usb, = devices.values()
        media = [entry for entry in descendants(usb) if entry.get("BSD Name")]
        halves = [[entry for entry in media if entry["BSD Name"] == bsd]
                  for bsd in (self.whole, self.part)]
        require(all(len(matches) == 1 for matches in halves),
                "disk and partition do not belong to the identified Echo Nano USB device")
        whole, part = (matches[0] for matches in halves)
        require(whole.get("Whole") is True and part.get("Whole") is False and
                any(entry is part for entry in descendants(whole)) and
                part.get("Size") == NANO_BYTES and part.get("Preferred Block Size") == 512,
                "invalid Nano IOMedia parent or partition geometry")
        offsets = [x for x in (current.get("PartitionMapPartitionOffset"), part.get("Base")) if x is not None]
        require(offsets and all(x == 32768 for x in offsets), "partition offset differs from the 32 KiB Nano layout")
        # An eject can affect USB hardware beyond the selected LUN. If the
        # same device exposes another media disk, stop before touching either.
        require(not any(entry.get("Whole") is True and entry is not whole for entry in media),
                "Nano also exposes microSD storage; safely eject and remove the card before retrying")
        require(not any(entry is not part and entry is not whole and entry.get("BSD Name")
                        for entry in descendants(whole)), "Nano physical disk has an unexpected sibling partition")
        ids = tuple(entry.get("IORegistryEntryID") for entry in (usb, whole, part))
        require(all(isinstance(i, int) and i > 0 for i in ids), "missing USB or media registry identifier")
        return (*ids, usb.get("USB Serial Number"))

    def check(self, *, mounted):
        require(self.validate(info(self.node), mounted=mounted) == self.identity,
                "Nano registry identity changed; remain connected")

    def ensure_mounted(self):
        if not info(self.node).get("MountPoint"):
            self.check(mounted=False)
            disk("mount", self.node)
            for _ in range(20):
                if info(self.node).get("MountPoint"):
                    break
                time.sleep(0.1)
        self.check(mounted=True)

    @contextmanager
    def partition(self):
        """Yield an unmounted reader. If needed, elevate only the fixed read-only dd."""
        self.check(mounted=True)
        disk("unmount", self.node)
        try:
            self.check(mounted=False)
            raw_node = f"/dev/r{self.part}"
            try:
                reader = open(raw_node, "rb", buffering=0)
            except PermissionError:
                if not self.elevated:
                    subprocess.run([SUDO, "-v"], check=True)
                    self.elevated = True
                self.check(mounted=False)
                with tempfile.TemporaryFile() as stream:
                    subprocess.run([SUDO, "-n", "/bin/dd", f"if={raw_node}", "bs=32768",
                                    "count=7999"], check=True, stdout=stream, stderr=subprocess.PIPE)
                    require(stream.seek(0, 2) == NANO_BYTES, "short raw Nano partition read")
                    self.check(mounted=False)
                    yield stream
            else:
                with reader:
                    yield reader
        finally:
            # Never remount a device that replaced the one we unmounted.
            self.check(mounted=False)
            self.ensure_mounted()
