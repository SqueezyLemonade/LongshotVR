"""AINB (version 0x407/0x408, the game's Sequence/*.ainb) read into a model and written back from it.

    f = Ainb(open(path, "rb").read())
    f.nodes[9].name = "MyModule.module"          # (the name's hash follows: murmur3, as the game's)
    f.input(9, "bool", "IsTitle").set_imm(True)
    out = f.write()

What is modelled, and written back from the model (the rest of the file is kept byte for byte): the header's 29 words, the
commands, the nodes (all 0x3c bytes of each), each node's parameter block head (its property and input/output ranges and
its ten plug counts and bases; the plug pointers and plug bodies after it are kept), the six property tables, the twelve
input/output tables, the table of modules a file calls, and the string pool. Strings are offsets into the pool, which is the
file's last section in every Sequence file (checked when read): a new string is appended to it, so nothing else moves.
Edits keep every table's size: names, values, sources, counts and plug counts are changed in place; nothing is inserted.

write() rebuilds every modelled byte from the model into a copy whose modelled bytes were zeroed first, so a file read and
written unchanged equals the original only if every modelled field is read and written exactly (vr/title3d/test_ainb.py runs
that on the player's own files and says how much of each file the model covers).

The format as read from the game's files (nothing of them is copied here): Splatoon 3 / Tears of the Kingdom's AINB layout,
documented by the community (dt12345's ainb tools), version 0x408 here. Only code, names and numbers are in this file.
"""
import struct

TYPES = ("s32", "bool", "f32", "string", "vec3", "ptr")
VALUE_SIZE = {"s32": 4, "bool": 4, "f32": 4, "string": 4, "vec3": 12, "ptr": 4}
NODE_SIZE, COMMAND_SIZE, HEADER_WORDS = 0x3C, 0x18, 29
# (header words by index: the offsets the model uses)
H_FILE_NAME, H_COMMANDS, H_NODES, H_POOL, H_PROPS, H_IO, H_MODULES = 2, 3, 4, 9, 11, 13, 23


def murmur3(data, seed=0):
    """MurmurHash3 x86 32-bit: the hash a node keeps of its name"""
    c1, c2, h, n = 0xCC9E2D51, 0x1B873593, seed, len(data) // 4
    rot = lambda x, r: ((x << r) | (x >> (32 - r))) & 0xFFFFFFFF
    for i in range(n):
        k = struct.unpack_from("<I", data, 4 * i)[0]
        h ^= (rot((k * c1) & 0xFFFFFFFF, 15) * c2) & 0xFFFFFFFF
        h = (rot(h, 13) * 5 + 0xE6546B64) & 0xFFFFFFFF
    tail, k = data[4 * n:], 0
    for i in reversed(range(len(tail))):
        k = (k << 8) | tail[i]
    if tail:
        h ^= (rot((k * c1) & 0xFFFFFFFF, 15) * c2) & 0xFFFFFFFF
    h ^= len(data)
    for s, m in ((16, 0x85EBCA6B), (13, 0xC2B2AE35)):
        h = ((h ^ (h >> s)) * m) & 0xFFFFFFFF
    return h ^ (h >> 16)


class Strings:
    """The pool: each string by its offset (from the pool's start), in the file's order; new ones appended"""

    def __init__(self, raw):
        if not raw.endswith(b"\0"):
            raise ValueError("the string pool does not end with a NUL")
        self.items, self.by_text, o = [], {}, 0
        for part in raw[:-1].split(b"\0"):
            self.items.append((o, part))
            self.by_text.setdefault(part, o)
            o += len(part) + 1
        self.size = o

    def at(self, off):
        off &= 0x3FFFFFFF   # (a name's top bits are flags in some tables)
        for o, s in self.items:   # (pools are small: a few KB)
            if o <= off < o + len(s) + 1:
                return s[off - o:].decode()
        raise KeyError(off)

    def offset(self, text):
        b = text.encode()
        if b not in self.by_text:
            self.items.append((self.size, b))
            self.by_text[b] = self.size
            self.size += len(b) + 1
        return self.by_text[b]

    def append_fixed(self, text, width):
        """text appended as a new entry (never shared) and a filler entry after it, the two taking width + 2 bytes whatever
        text's length: files that differ only in this text are then the same layout byte for byte (the 3D title's kept scene,
        rewritten in guest memory for another map: vr/camera/view_host.c). Its offset"""
        b = text.encode()
        if len(b) >= width:
            raise ValueError("%r is longer than %d" % (text, width - 1))
        at = self.size
        self.items.append((at, b))
        self.size += len(b) + 1
        self.items.append((self.size, b"~" * (width - len(b))))
        self.size += width - len(b) + 1
        return at

    def write(self):
        return b"".join(s + b"\0" for _, s in self.items)


class Record:
    """A fixed-size record: named fields at offsets with struct formats, written back where they were read"""
    FIELDS = ()   # (name, offset, format)

    def __init__(self, data, at):
        self.at = at
        for name, off, fmt in self.FIELDS:
            v = struct.unpack_from("<" + fmt, data, at + off)
            setattr(self, name, v[0] if len(v) == 1 else v)

    def write(self, out, covered):
        for name, off, fmt in self.FIELDS:
            v = getattr(self, name)
            struct.pack_into("<" + fmt, out, self.at + off, *(v if isinstance(v, tuple) else (v,)))
            covered.append((self.at + off, struct.calcsize("<" + fmt)))


class Command(Record):
    FIELDS = (("name_off", 0, "I"), ("guid", 4, "16s"), ("main", 0x14, "H"), ("secondary", 0x16, "H"))


class Node(Record):
    FIELDS = (("type", 0, "H"), ("index", 2, "H"), ("attachments", 4, "H"), ("flags", 6, "B"), ("pad", 7, "B"),
              ("name_off", 8, "I"), ("name_hash", 0xC, "I"), ("unknown_10", 0x10, "I"), ("param", 0x14, "I"),
              ("rest", 0x18, "20s"), ("guid", 0x2C, "16s"))


class Params(Record):
    """A node's parameter block head: (base, count) of its properties by type, (in base, in count, out base, out count) of its
    inputs and outputs by type, and (count, base) of its ten kinds of plug"""
    FIELDS = (("props", 0, "12I"), ("io", 0x30, "24I"), ("plugs", 0x90, "20B"))

    def prop_range(self, t):
        k = TYPES.index(t)
        return self.props[2 * k], self.props[2 * k + 1]

    def io_range(self, t):
        k = TYPES.index(t)
        return self.io[4 * k:4 * k + 4]

    def set_io_range(self, t, in_base, in_count, out_base, out_count):
        k, io = TYPES.index(t), list(self.io)
        io[4 * k:4 * k + 4] = in_base, in_count, out_base, out_count
        self.io = tuple(io)

    def set_prop_range(self, t, base, count):
        k, p = TYPES.index(t), list(self.props)
        p[2 * k:2 * k + 2] = base, count
        self.props = tuple(p)

    def plug(self, kind):
        return self.plugs[2 * kind], self.plugs[2 * kind + 1]   # (count, base)

    def set_plug_count(self, kind, count):
        p = list(self.plugs)
        p[2 * kind] = count
        self.plugs = tuple(p)


def _entry_class(fields):
    return type("Entry", (Record,), {"FIELDS": fields})


def _in_fields(t):
    if t == "ptr":
        return (("name_off", 0, "I"), ("unknown_4", 4, "I"), ("src", 8, "h"), ("plug", 10, "h"), ("rest", 12, "8s"))
    return (("name_off", 0, "I"), ("src", 4, "h"), ("plug", 6, "h"), ("unknown_8", 8, "I"), ("value", 0xC, "%ds" % VALUE_SIZE[t]))


def _out_fields(t):
    return (("name_off", 0, "I"),) + ((("rest", 4, "4s"),) if t == "ptr" else (("rest", 4, "%ds" % VALUE_SIZE[t]),))


def _prop_fields(t):
    if t == "ptr":
        return (("name_off", 0, "I"), ("value_name", 4, "I"), ("rest", 8, "4s"))
    return (("name_off", 0, "I"), ("unknown_4", 4, "I"), ("value", 8, "%ds" % VALUE_SIZE[t]))


def _pack(t, v):
    if t in ("s32",):
        return struct.pack("<i", v)
    if t == "bool":
        return struct.pack("<I", 1 if v else 0)
    if t == "f32":
        return struct.pack("<f", v)
    if t == "vec3":
        return struct.pack("<3f", *v)
    raise ValueError(t)


class Input:
    def __init__(self, f, t, entry):
        self.f, self.t, self.e = f, t, entry

    @property
    def name(self):
        return self.f.strings.at(self.e.name_off)

    def rename(self, name):
        self.e.name_off = self.f.strings.offset(name)

    def set_imm(self, v, like=None):
        """An immediate value: no source node. like: another immediate entry whose plug and unknown words to copy (an
        immediate's plug and word 8 are not the linked entry's)"""
        if self.t == "ptr":
            raise ValueError("a pointer input has no immediate")
        self.e.src = -1
        if like is not None:
            self.e.plug, self.e.unknown_8 = like.e.plug, like.e.unknown_8
        self.e.value = struct.pack("<I", self.f.strings.offset(v)) if self.t == "string" else _pack(self.t, v)

    @property
    def imm(self):
        if self.e.src >= 0:
            return None
        if self.t == "string":
            return self.f.strings.at(struct.unpack("<I", self.e.value)[0])
        return {"s32": lambda b: struct.unpack("<i", b)[0], "bool": lambda b: bool(struct.unpack("<I", b)[0]),
                "f32": lambda b: struct.unpack("<f", b)[0], "vec3": lambda b: struct.unpack("<3f", b)}[self.t](self.e.value)


class NodeView:
    """A node with its name, hash and parameters: f.nodes[i]"""

    def __init__(self, f, n):
        self.f, self.n = f, n

    @property
    def name(self):
        return self.f.strings.at(self.n.name_off)

    @name.setter
    def name(self, text):
        self.n.name_off = self.f.strings.offset(text)
        self.n.name_hash = murmur3(text.encode()) if text else 0

    @property
    def params(self):
        return self.f.params.get(self.n.param)


class Ainb:
    def __init__(self, data):
        self.data = bytes(data)
        d = self.data
        if d[:4] != b"AIB ":
            raise ValueError("not an AINB file")
        self.header = list(struct.unpack_from("<%dI" % HEADER_WORDS, d, 0))
        self.version = self.header[1]
        if self.version not in (0x407, 0x408):
            raise ValueError("AINB version %#x: only 0x407 and 0x408 are known" % self.version)
        pool = self.header[H_POOL]
        if any(0 < v and v > pool for i, v in enumerate(self.header) if i >= 8 and v <= len(d)):
            raise ValueError("a section after the string pool: strings cannot be appended")
        self.strings = Strings(d[pool:])
        self.commands = [Command(d, 0x74 + COMMAND_SIZE * i) for i in range(self.header[H_COMMANDS])]
        first = 0x74 + COMMAND_SIZE * len(self.commands)
        self._nodes = [Node(d, first + NODE_SIZE * i) for i in range(self.header[H_NODES])]
        self.nodes = [NodeView(self, n) for n in self._nodes]
        self.params = {n.param: Params(d, n.param) for n in self._nodes if n.param}
        # (the property and input/output tables: each type's entries as far as the nodes use them)
        props = list(struct.unpack_from("<6I", d, self.header[H_PROPS]))
        ios = list(struct.unpack_from("<12I", d, self.header[H_IO]))
        self.prop_table_offsets, self.io_table_offsets = props, ios
        def used(get):
            return max([sum(get(p)) for p in self.params.values()] or [0])
        self.props, self.ins, self.outs = {}, {}, {}
        for k, t in enumerate(TYPES):
            self.props[t] = self._table(props[k], used(lambda p: p.prop_range(t)), _prop_fields(t),
                                        8 + (4 if t == "ptr" else VALUE_SIZE[t]))
            self.ins[t] = self._table(ios[2 * k], used(lambda p: p.io_range(t)[:2]), _in_fields(t),
                                      0x14 if t == "ptr" else 0xC + VALUE_SIZE[t])
            self.outs[t] = self._table(ios[2 * k + 1], used(lambda p: p.io_range(t)[2:]), _out_fields(t),
                                       8 if t == "ptr" else 4 + VALUE_SIZE[t])
        m = self.header[H_MODULES]
        count = struct.unpack_from("<I", d, m)[0] if m else 0
        Mod = _entry_class((("path_off", 0, "I"), ("category_off", 4, "I"), ("instances", 8, "I")))
        self.module_count_at = m
        self.module_count = count
        self.modules = [Mod(d, m + 4 + 12 * i) for i in range(count)]

    def _table(self, start, count, fields, stride):
        if not start or not count:
            return []
        if start + stride * count > self.header[H_POOL]:
            raise ValueError("a table runs into the string pool")
        cls = _entry_class(fields)
        return [cls(self.data, start + stride * i) for i in range(count)]

    # ---- reading and editing
    @property
    def file_name(self):
        return self.strings.at(self.header[H_FILE_NAME])

    @file_name.setter
    def file_name(self, text):
        self.header[H_FILE_NAME] = self.strings.offset(text)

    def plug_targets(self, i, kind):
        """The nodes node i's plugs of that kind point to, in order (read from the file as read: plug bodies are not edited)"""
        p = self.nodes[i].params
        if not p:
            return []
        count, base = p.plug(kind)
        at = self.nodes[i].n.param + 0xA4
        return [struct.unpack_from("<I", self.data, struct.unpack_from("<I", self.data, at + 4 * (base + j))[0])[0]
                for j in range(count)]

    def node_index(self, name, nth=0):
        hits = [i for i, n in enumerate(self.nodes) if n.name == name]
        if len(hits) <= nth:
            raise KeyError("no node %r" % name)
        return hits[nth]

    def inputs(self, i, t):
        p = self.nodes[i].params
        if not p:
            return []
        base, count = p.io_range(t)[:2]
        return [Input(self, t, e) for e in self.ins[t][base:base + count]]

    def input(self, i, t, name):
        for x in self.inputs(i, t):
            if x.name == name:
                return x
        raise KeyError("node #%d has no %s input %r" % (i, t, name))

    def prop_entries(self, i, t):
        p = self.nodes[i].params
        base, count = p.prop_range(t) if p else (0, 0)
        return self.props[t][base:base + count]

    def module_entry(self, path):
        for m in self.modules:
            if self.strings.at(m.path_off) == path:
                return m
        raise KeyError("no module %r in the module table" % path)

    # ---- writing
    def records(self):
        yield from self.commands
        yield from self._nodes
        yield from self.params.values()
        for tables in (self.props, self.ins, self.outs):
            for entries in tables.values():
                yield from entries
        yield from self.modules

    def write(self, coverage=None):
        pool = self.header[H_POOL]
        body = bytearray(self.data[:pool])
        covered = [(0, 4 * HEADER_WORDS)]
        regions = []
        for r in self.records():
            for name, off, fmt in r.FIELDS:
                regions.append((r.at + off, struct.calcsize("<" + fmt)))
        if self.module_count_at:
            regions.append((self.module_count_at, 4))
        for o, n in regions:   # (every modelled byte zeroed, then written from the model)
            body[o:o + n] = bytes(n)
        body[:4 * HEADER_WORDS] = bytes(4 * HEADER_WORDS)
        struct.pack_into("<%dI" % HEADER_WORDS, body, 0, *self.header)
        for r in self.records():
            r.write(body, covered)
        if self.module_count_at:
            struct.pack_into("<I", body, self.module_count_at, self.module_count)
            covered.append((self.module_count_at, 4))
        out = bytes(body) + self.strings.write()
        if coverage is not None:
            mask = bytearray(len(out))
            for o, n in covered:
                mask[o:o + n] = b"\1" * n
            mask[pool:] = b"\1" * (len(out) - pool)
            coverage.append(sum(mask) / len(out))
        return out
