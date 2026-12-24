"""Makes assets/patched/Athena_PlayerController from Fortnite 4.1's own copy.

"cheat <command>" does nothing on PS4: AFortPlayerController::Cheat returns at once when the player has no
CheatManager, and only the server (or Core's PC client) creates one. This adds one line to the start of the player's
BeginPlay event, which runs once for each match:

    CheatManager = GameplayStatics.SpawnObject(FortCheatManager, self)

Usage: python add_cheat_manager.py <folder with the original .uasset and .uexp> <output folder>
"""
import os
import struct
import sys

NAME = "Athena_PlayerController"
EVENT = "ReceiveBeginPlay"


def table(poly, reflected):
    out = []
    for i in range(256):
        c = i if reflected else i << 24
        for _ in range(8):
            if reflected:
                c = (c >> 1) ^ poly if c & 1 else c >> 1
            else:
                c = ((c << 1) ^ poly if c & 0x80000000 else c << 1) & 0xFFFFFFFF
        out.append(c)
    return out


OLD_CRC, CRC = table(0x04C11DB7, False), table(0xEDB88320, True)


def name_hashes(text):
    """The two hashes the engine stores after each name, and trusts when it loads the file."""
    h = 0
    for b in text.upper().encode("ascii"):
        h = (h >> 8) ^ OLD_CRC[(h ^ b) & 255]
    c = 0xFFFFFFFF
    for b in text.encode("ascii"):
        for v in (b, 0, 0, 0):
            c = (c >> 8) ^ CRC[(c ^ v) & 255]
    return struct.pack("<HH", h & 0xFFFF, (c ^ 0xFFFFFFFF) & 0xFFFF)


class Package:
    """A cooked UE 4.20 package split into .uasset (tables) and .uexp (data)."""

    def __init__(self, uasset, uexp):
        a = uasset
        versions = struct.unpack_from("<i", a, 20)[0]
        self.header_at = 24 + 20 * versions
        self.header = struct.unpack_from("<i", a, self.header_at)[0]
        assert self.header == len(a)
        folder = struct.unpack_from("<i", a, self.header_at + 4)[0]
        self.counts_at = self.header_at + 8 + folder + 4
        (names, name_at, texts, _, exports, export_at, imports, import_at, depends_at) = struct.unpack_from(
            "<9i", a, self.counts_at)
        assert texts == 0 and (export_at + 104 * exports) == depends_at
        self.head = bytearray(a[:name_at])
        self.names, p = [], name_at
        for _ in range(names):
            n = struct.unpack_from("<i", a, p)[0]
            assert n > 0
            text = a[p + 4:p + 3 + n].decode("ascii")
            assert a[p + 4 + n:p + 8 + n] == name_hashes(text), text
            self.names.append(text)
            p += 8 + n
        assert p == import_at
        self.imports = [struct.unpack_from("<7i", a, import_at + 28 * i) for i in range(imports)]
        assert import_at + 28 * imports == export_at
        self.exports = [bytearray(a[export_at + 104 * i:export_at + 104 * (i + 1)]) for i in range(exports)]
        # Summary tail: asset registry offset, bulk data start, ..., preload dependency count and offset.
        count, preload_at = struct.unpack_from("<2i", a, name_at - 8)
        self.middle = a[depends_at:preload_at]
        self.registry_from_depends = struct.unpack_from("<i", a, name_at - 28)[0] - depends_at
        assert self.registry_from_depends == 4 * exports
        deps = struct.unpack_from(f"<{count}i", a, preload_at)
        assert preload_at + 4 * count == len(a)
        self.data, self.deps, used = [], [], 0
        for e in self.exports:
            size, at = struct.unpack_from("<qq", e, 28)
            self.data.append(uexp[at - self.header:at - self.header + size])
            first, *lengths = struct.unpack_from("<5i", e, 84)
            groups = []
            for length in lengths:
                groups.append(list(deps[first:first + length]) if length else [])
                first += length
                used += length
            self.deps.append(groups)
        assert used == count
        self.tail = uexp[sum(map(len, self.data)):]
        assert len(self.tail) == 4

    def name(self, text):
        if text not in self.names:
            self.names.append(text)
        return self.names.index(text)

    def add_import(self, package, kind, outer, text):
        entry = (self.name(package), 0, self.name(kind), 0, outer, self.name(text), 0)
        if entry not in self.imports:
            self.imports.append(entry)
        return -self.imports.index(entry) - 1

    def export(self, text):
        found = [i for i, e in enumerate(self.exports) if struct.unpack_from("<2i", e, 16) == (self.names.index(text), 0)]
        assert len(found) == 1
        return found[0]

    def save(self):
        names = b"".join(struct.pack("<i", len(t) + 1) + t.encode("ascii") + b"\0" + name_hashes(t) for t in self.names)
        name_at = len(self.head)
        import_at = name_at + len(names)
        export_at = import_at + 28 * len(self.imports)
        depends_at = export_at + 104 * len(self.exports)
        preload_at = depends_at + len(self.middle)
        deps = [d for groups in self.deps for g in groups for d in g]
        header = preload_at + 4 * len(deps)
        at, first = header, 0
        for e, data, groups in zip(self.exports, self.data, self.deps):
            struct.pack_into("<qq", e, 28, len(data), at)
            at += len(data)
            count = sum(map(len, groups))
            struct.pack_into("<5i", e, 84, first if count else -1, *map(len, groups))
            first += count
        head = bytearray(self.head)
        struct.pack_into("<i", head, self.header_at, header)
        struct.pack_into("<9i", head, self.counts_at, len(self.names), name_at, 0, 0, len(self.exports), export_at,
                         len(self.imports), import_at, depends_at)
        # Generation record: export and name counts, right after the file's 16-byte id and a count of 1.
        generation = self.counts_at + 36 + 16 + 16
        assert struct.unpack_from("<2i", head, generation) == (1, len(self.exports))
        struct.pack_into("<i", head, generation + 8, len(self.names))
        struct.pack_into("<i", head, name_at - 28, depends_at + self.registry_from_depends)
        struct.pack_into("<q", head, name_at - 24, at)
        struct.pack_into("<2i", head, name_at - 8, len(deps), preload_at)
        uasset = bytes(head) + names + b"".join(struct.pack("<7i", *i) for i in self.imports) + b"".join(
            self.exports) + self.middle + struct.pack(f"<{len(deps)}i", *deps)
        assert len(uasset) == header
        return uasset, b"".join(self.data) + self.tail


def add_cheat_manager(k):
    core, engine, game = (k.add_import("/Script/CoreUObject", "Package", 0, "/Script/" + n)
                          for n in ("CoreUObject", "Engine", "FortniteGame"))
    controller = k.add_import("/Script/CoreUObject", "Class", engine, "PlayerController")
    field = k.add_import("/Script/CoreUObject", "ObjectProperty", controller, "CheatManager")
    statics = k.add_import("/Script/CoreUObject", "Class", engine, "GameplayStatics")
    library = k.add_import("/Script/Engine", "GameplayStatics", engine, "Default__GameplayStatics")
    spawn = k.add_import("/Script/CoreUObject", "Function", statics, "SpawnObject")
    manager = k.add_import("/Script/CoreUObject", "Class", game, "FortCheatManager")

    # Instruction bytes. An object reference is 4 bytes in the file and 8 once loaded; both sizes are stored.
    ref = lambda index: struct.pack("<i", index)
    call = b"\x1c" + ref(spawn) + b"\x20" + ref(manager) + b"\x17" + b"\x16"     # SpawnObject(FortCheatManager, self)
    call_loaded = len(call) + 2 * 4
    line = (b"\x5f" + b"\x01" + ref(field) +                                      # CheatManager =
            b"\x19" + b"\x20" + ref(library) + struct.pack("<I", call_loaded) + ref(field) + call)  # on GameplayStatics
    line_loaded = len(line) + 5 * 4

    i = k.export(EVENT)
    old = k.data[i]
    children = struct.unpack_from("<i", old, 16)[0]
    at = 20 + 4 * children
    loaded, stored = struct.unpack_from("<2i", old, at)
    script = old[at + 8:at + 8 + stored]
    assert script[:1] == b"\x1b" and script[-3:] == b"\x04\x0b\x53"    # One call, then return: no jumps to correct
    k.data[i] = old[:at] + struct.pack("<2i", loaded + line_loaded, stored + len(line)) + line + old[at + 8:]
    needs = k.deps[i][1]                                               # Created before this event is read
    needs += [d for d in (library, statics, spawn, controller, field, manager) if d not in needs]


def main(source, target):
    read = lambda ext: open(os.path.join(source, NAME + ext), "rb").read()
    original = read(".uasset"), read(".uexp")
    assert Package(*original).save() == original, "this tool cannot rebuild the original file exactly"
    k = Package(*original)
    add_cheat_manager(k)
    for ext, data in zip((".uasset", ".uexp"), k.save()):
        with open(os.path.join(target, NAME + ext), "wb") as f:
            f.write(data)
        print(NAME + ext, len(data))


if __name__ == "__main__":
    main(*sys.argv[1:])
