#!/usr/bin/env python3
"""Checks a FAT32 card image and lists its files with SHA-256. Reads only; needs nothing but Python 3.

    tools/fatcheck.py card.img [--json] [--quiet]

Exit code: 0 clean, 1 lost clusters or a wrong free count only, 2 damage, 3 not a FAT32 image.
Written from Microsoft's "FAT32 File System Specification" 1.03. It shares no code with the firmware or with
the checker inside the tests (tests/support/card_check.cpp), so that the three can contradict each other.
"""
import argparse
import hashlib
import json
import struct
import sys
from array import array

END = 0x0FFFFFF8


class NotFat32(Exception):
    pass


class Card:
    def __init__(self, file):
        self.file = file
        start = 0
        boot = self.sectors(0, 1)
        if boot[510:512] != b"\x55\xaa":
            raise NotFat32("no boot signature")
        if boot[0] not in (0xEB, 0xE9):
            start = struct.unpack_from("<I", boot, 446 + 8)[0]
            boot = self.sectors(start, 1)
        size, per_cluster, reserved, copies, root16 = struct.unpack_from("<HBHBH", boot, 11)
        fat16 = struct.unpack_from("<H", boot, 22)[0]
        total, fat_size = struct.unpack_from("<II", boot, 32)
        if boot[510:512] != b"\x55\xaa" or size != 512 or not per_cluster or per_cluster & (per_cluster - 1) or root16 or fat16 or not fat_size or not copies:
            raise NotFat32("no FAT32 volume")
        self.root = struct.unpack_from("<I", boot, 44)[0]
        self.info = start + struct.unpack_from("<H", boot, 48)[0]
        self.cluster_bytes = per_cluster * 512
        self.per_cluster = per_cluster
        first = start + reserved
        self.data = first + copies * fat_size
        self.count = (total - reserved - copies * fat_size) // per_cluster
        if self.count < 65525:
            raise NotFat32("too few clusters for FAT32")
        tables = []
        for copy in range(copies):
            table = array("I")
            table.frombytes(self.sectors(first + copy * fat_size, fat_size)[: 4 * (self.count + 2)])
            if sys.byteorder == "big":
                table.byteswap()
            tables.append(table)
        self.fat = tables[0]
        self.copies_equal = all(t == tables[0] for t in tables)

    def sectors(self, at, count):
        self.file.seek(at * 512)
        data = self.file.read(count * 512)
        if len(data) != count * 512:
            raise NotFat32("image ends early")
        return data

    def cluster(self, number):
        return self.sectors(self.data + (number - 2) * self.per_cluster, self.per_cluster)


class Check:
    def __init__(self, card):
        self.card = card
        self.errors = []
        self.files = []
        self.owner = {}
        self.excess = 0
        root = self.chain(card.root, "/")
        if not root:
            self.errors.append("/: no root folder")
        self.folder(root, "", 0)
        in_use = [c for c in range(2, card.count + 2) if card.fat[c] & 0x0FFFFFFF]
        self.lost = [c for c in in_use if c not in self.owner and card.fat[c] & 0x0FFFFFFF != 0x0FFFFFF7]
        self.free = card.count - len(in_use)
        info = card.sectors(card.info, 1)
        stated = struct.unpack_from("<I", info, 488)[0]
        self.stated = None if stated == 0xFFFFFFFF or info[:4] != b"RRaA" else stated
        if not card.copies_equal:
            self.errors.append("the copies of the FAT differ")

    def chain(self, cluster, path):
        found = []
        while True:
            if not 2 <= cluster < self.card.count + 2:
                self.errors.append(f"{path}: points outside the card ({cluster})")
                return found
            if cluster in self.owner:
                self.errors.append(f"{path}: crossed with {self.owner[cluster]} at cluster {cluster}")
                return found
            self.owner[cluster] = path
            found.append(cluster)
            cluster = self.card.fat[cluster] & 0x0FFFFFFF
            if cluster >= END:
                return found
            if cluster == 0:
                self.errors.append(f"{path}: chain leads into free space")
                return found

    def folder(self, clusters, path, depth):
        if depth > 64:
            self.errors.append(f"{path}: too deep")
            return
        parts, names = [], set()
        for cluster in clusters:
            data = self.card.cluster(cluster)
            for at in range(0, len(data), 32):
                entry = data[at:at + 32]
                kind = entry[11]
                if entry[0] == 0:
                    return
                if entry[0] == 0xE5:
                    parts = []
                    continue
                if kind & 0x3F == 0x0F:
                    parts.append(entry)
                    continue
                long_parts, parts = parts, []
                if kind & 0x08 or entry[0] == 0x2E:
                    continue
                name = self.name(entry, long_parts, path)
                full = f"{path}/{name}"
                if name.lower() in names:
                    self.errors.append(f"{full}: twice")
                names.add(name.lower())
                high, low, size = struct.unpack_from("<H4xHI", entry, 20)
                first = high << 16 | low
                chain = self.chain(first, full) if first else []
                if kind & 0x10:
                    if not chain:
                        self.errors.append(f"{full}: folder without a cluster")
                    self.folder(chain, full, depth + 1)
                    continue
                need = -(-size // self.card.cluster_bytes)
                if len(chain) < need:
                    self.errors.append(f"{full}: shorter than its size")
                self.excess += max(0, len(chain) - need)
                digest, left = hashlib.sha256(), size
                for c in chain[:need]:
                    digest.update(self.card.cluster(c)[:left])
                    left -= min(left, self.card.cluster_bytes)
                self.files.append({"path": full, "size": size, "sha256": digest.hexdigest()})

    def name(self, entry, long_parts, path):
        base, extension = entry[:8].decode("cp437").rstrip(), entry[8:11].decode("cp437").rstrip()
        if entry[12] & 0x08:
            base = base.lower()
        if entry[12] & 0x10:
            extension = extension.lower()
        short = base + ("." + extension if extension else "")
        if not long_parts:
            return short
        total = 0
        for byte in entry[:11]:
            total = ((total >> 1) + ((total & 1) << 7) + byte) & 0xFF
        order = [p[0] & 0x3F for p in long_parts]
        if any(p[13] != total for p in long_parts) or order != list(range(len(order), 0, -1)):
            self.errors.append(f"{path}/{short}: its long name belongs to something else")
            return short
        raw = b"".join(p[1:11] + p[14:26] + p[28:32] for p in reversed(long_parts))
        return raw.decode("utf-16-le", "replace").split("\0")[0]


def main():
    options = argparse.ArgumentParser(description="Checks a FAT32 card image and lists its files with SHA-256.")
    options.add_argument("image")
    options.add_argument("--json", action="store_true", help="everything as JSON")
    options.add_argument("--quiet", action="store_true", help="no list of files")
    args = options.parse_args()
    try:
        with open(args.image, "rb") as file:
            check = Check(Card(file))
    except (NotFat32, struct.error) as error:
        print(f"{args.image}: {error}", file=sys.stderr)
        return 3
    wrong_count = check.stated is not None and check.stated != check.free
    if args.json:
        print(json.dumps({"errors": check.errors, "lost_clusters": len(check.lost), "excess_clusters": check.excess,
                          "free_clusters": check.free, "stated_free_clusters": check.stated,
                          "cluster_bytes": check.card.cluster_bytes, "files": check.files}, indent=1))
    else:
        if not args.quiet:
            for f in sorted(check.files, key=lambda f: f["path"]):
                print(f"{f['sha256']}  {f['size']:>10}  {f['path']}")
        for error in check.errors:
            print("DAMAGE", error)
        print(f"{len(check.files)} files, {len(check.errors)} errors, {len(check.lost)} lost clusters, "
              f"{check.excess} beyond the end of files, {check.free} free, {'unknown' if check.stated is None else check.stated} stated")
    return 2 if check.errors else 1 if check.lost or check.excess or wrong_count else 0


if __name__ == "__main__":
    sys.exit(main())
