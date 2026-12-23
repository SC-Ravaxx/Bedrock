#!/usr/bin/env python3
"""
Records read straight off the game's database, Data/Game2.dcb (DataCore
version 8), for those the XML of unforge does not have: it writes one file a
record path, and of the records that share a path only the last is left. All
213 ResourceTypes of 5.0 say resourcetypedatabase.xml.

    for name, guid, fields in Dcb("<extract-dir>/Data/Game2.dcb").records("ResourceType"):

`fields` is what the record says in texts and in references to other records -
a text or its key with the @, a GUID or "" for none -, with a dictionary for
every structure it holds, {} for one that is not there. Numbers and lists are
passed over.
"""
import mmap, struct

VERSION = 8
RECORD_SIZE = 36
# A property's type: a structure in place, one of the record's own elsewhere, a text, a text's key, another record
CLASS, OWNED, TEXT, TEXT_KEY, REFERENCE = 0x010, 0x110, 0x00A, 0x00D, 0x310
# ...and the bytes each type but the structure takes in its record
SIZES = {0x001: 1, 0x002: 1, 0x003: 2, 0x004: 4, 0x005: 8, 0x006: 1, 0x007: 2, 0x008: 4, 0x009: 8, TEXT: 4, 0x00B: 4,
         0x00C: 8, TEXT_KEY: 4, 0x00E: 16, 0x00F: 4, OWNED: 8, 0x210: 8, REFERENCE: 20}
LIST_SIZE = 8
# The lists' values stand between the records and the texts: the bytes each takes, in the order the header counts them
VALUE_SIZES = (1, 1, 2, 4, 8, 1, 2, 4, 8, 4, 8, 16, 4, 4, 4, 8, 8, 20, 4)
NONE = 0xFFFFFFFF   # no parent, no structure


def guid_text(raw):
    c, b, a = struct.unpack_from("<HHI", raw)
    rest = raw[15:7:-1].hex()
    return "%08x-%04x-%04x-%s-%s" % (a, b, c, rest[:4], rest[4:])


class Dcb:
    def __init__(self, path):
        with open(path, "rb") as f:
            self.raw = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        version = struct.unpack_from("<I", self.raw, 4)[0]
        if version != VERSION:
            raise SystemExit("%s: DataCore version %d, not %d" % (path, version, VERSION))
        structs, properties, enums, mappings, self.record_count = struct.unpack_from("<5I", self.raw, 16)
        values = struct.unpack_from("<%dI" % len(VALUE_SIZES), self.raw, 36)
        texts, names = struct.unpack_from("<2I", self.raw, 112)
        at = 120
        self.structs, at = self._table("<IIHHI", structs, at)         # name, parent, how many properties, the first
        self.properties, at = self._table("<IHHHH", properties, at)   # name, structure, type, list or not
        at += 8 * enums
        mapped, at = self._table("<II", mappings, at)                 # how many of a structure
        self.records_at = at
        self.texts_at = at + RECORD_SIZE * self.record_count + sum(n * size for n, size in zip(values, VALUE_SIZES))
        self.names_at = self.texts_at + texts
        at = self.names_at + names
        self.sizes, self.first = {}, {}
        for count, kind in mapped:
            self.first[kind] = at
            at += count * self._size(kind)
        if at != len(self.raw):
            raise SystemExit("%s: laid out for %d bytes, has %d" % (path, at, len(self.raw)))

    def records(self, type_name):
        """(name, GUID, fields) of every record of a type, by the type's name."""
        kinds = {i for i, s in enumerate(self.structs) if self._text(self.names_at, s[0]) == type_name}
        for i in range(self.record_count):
            at = self.records_at + RECORD_SIZE * i
            name, _, _, kind = struct.unpack_from("<4I", self.raw, at)
            if kind not in kinds:
                continue
            instance = struct.unpack_from("<H", self.raw, at + 32)[0]
            yield (self._text(self.names_at, name).split(".", 1)[-1], guid_text(self.raw[at + 16:at + 32]),
                   self._instance(kind, instance))

    def _table(self, row, count, at):
        size = struct.calcsize(row)
        return [struct.unpack_from(row, self.raw, at + size * i) for i in range(count)], at + size * count

    def _text(self, base, offset):
        return self.raw[base + offset:self.raw.find(b"\0", base + offset)].decode("utf-8", "replace")

    def _properties(self, kind):
        """A structure's properties, its parents' first."""
        _, parent, count, first, _ = self.structs[kind]
        return (self._properties(parent) if parent != NONE else []) + self.properties[first:first + count]

    def _size(self, kind):
        if kind not in self.sizes:
            self.sizes[kind] = sum(LIST_SIZE if is_list else self._size(inner) if type_id == CLASS else SIZES[type_id]
                                   for _, inner, type_id, is_list, _ in self._properties(kind))
        return self.sizes[kind]

    def _instance(self, kind, number):
        return self._fields(kind, self.first[kind] + number * self._size(kind))

    def _fields(self, kind, at):
        fields = {}
        for name, inner, type_id, is_list, _ in self._properties(kind):
            key = self._text(self.names_at, name)
            if is_list:
                at += LIST_SIZE
            elif type_id == CLASS:
                fields[key] = self._fields(inner, at)
                at += self._size(inner)
            else:
                if type_id in (TEXT, TEXT_KEY):
                    fields[key] = self._text(self.texts_at, struct.unpack_from("<I", self.raw, at)[0])
                elif type_id == REFERENCE:
                    guid = self.raw[at + 4:at + 20]
                    fields[key] = guid_text(guid) if any(guid) else ""
                elif type_id == OWNED:
                    owned, number = struct.unpack_from("<II", self.raw, at)
                    fields[key] = self._instance(owned, number) if owned != NONE else {}
                at += SIZES[type_id]
        return fields
