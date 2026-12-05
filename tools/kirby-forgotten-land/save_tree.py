#!/usr/bin/env python3
"""Print the key tree of a Kirby and the Forgotten Land save file (MessagePack).

  save_tree.py <file0> [max_depth]

Shows names, types and sizes only; long arrays are summarised by their first element.
"""
import struct
import sys


def decode(b, p):
    t = b[p]
    if t <= 0x7F:
        return t, p + 1
    if 0x80 <= t <= 0x8F:
        return decode_map(b, p + 1, t & 0x0F)
    if 0x90 <= t <= 0x9F:
        return decode_array(b, p + 1, t & 0x0F)
    if 0xA0 <= t <= 0xBF:
        n = t & 0x1F
        return b[p + 1:p + 1 + n].decode("utf-8", "replace"), p + 1 + n
    if t >= 0xE0:
        return t - 0x100, p + 1
    if t == 0xC0:
        return None, p + 1
    if t == 0xC2:
        return False, p + 1
    if t == 0xC3:
        return True, p + 1
    if t in (0xC4, 0xC5, 0xC6):
        w = 1 << (t - 0xC4)
        n = int.from_bytes(b[p + 1:p + 1 + w], "big")
        return bytes(b[p + 1 + w:p + 1 + w + n]), p + 1 + w + n
    if t in (0xC7, 0xC8, 0xC9):
        w = 1 << (t - 0xC7)
        n = int.from_bytes(b[p + 1:p + 1 + w], "big")
        return ("ext", b[p + 1 + w], bytes(b[p + 2 + w:p + 2 + w + n])), p + 2 + w + n
    if t == 0xCA:
        return struct.unpack_from(">f", b, p + 1)[0], p + 5
    if t == 0xCB:
        return struct.unpack_from(">d", b, p + 1)[0], p + 9
    if 0xCC <= t <= 0xCF:
        w = 1 << (t - 0xCC)
        return int.from_bytes(b[p + 1:p + 1 + w], "big"), p + 1 + w
    if 0xD0 <= t <= 0xD3:
        w = 1 << (t - 0xD0)
        return int.from_bytes(b[p + 1:p + 1 + w], "big", signed=True), p + 1 + w
    if 0xD4 <= t <= 0xD8:
        n = 1 << (t - 0xD4)
        return ("ext", b[p + 1], bytes(b[p + 2:p + 2 + n])), p + 2 + n
    if t in (0xD9, 0xDA, 0xDB):
        w = 1 << (t - 0xD9)
        n = int.from_bytes(b[p + 1:p + 1 + w], "big")
        return b[p + 1 + w:p + 1 + w + n].decode("utf-8", "replace"), p + 1 + w + n
    if t in (0xDC, 0xDD):
        w = 2 if t == 0xDC else 4
        return decode_array(b, p + 1 + w, int.from_bytes(b[p + 1:p + 1 + w], "big"))
    if t in (0xDE, 0xDF):
        w = 2 if t == 0xDE else 4
        return decode_map(b, p + 1 + w, int.from_bytes(b[p + 1:p + 1 + w], "big"))
    raise ValueError(f"unknown type byte {t:#x} at {p:#x}")


def decode_map(b, p, n):
    out = {}
    for _ in range(n):
        k, p = decode(b, p)
        v, p = decode(b, p)
        out[k] = v
    return out, p


def decode_array(b, p, n):
    out = []
    for _ in range(n):
        v, p = decode(b, p)
        out.append(v)
    return out, p


def show(v, name, depth, max_depth):
    pad = "  " * depth
    if isinstance(v, dict):
        print(f"{pad}{name}: map[{len(v)}]")
        if depth < max_depth:
            for k, x in v.items():
                show(x, str(k), depth + 1, max_depth)
    elif isinstance(v, list):
        kinds = {type(x).__name__ for x in v}
        if v and all(not isinstance(x, (dict, list)) for x in v):
            head = ", ".join(repr(x) for x in v[:8])
            print(f"{pad}{name}: array[{len(v)}] of {'/'.join(sorted(kinds))}: {head}{' ...' if len(v) > 8 else ''}")
        else:
            print(f"{pad}{name}: array[{len(v)}] of {'/'.join(sorted(kinds))}")
            if v and depth < max_depth:
                show(v[0], "[0]", depth + 1, max_depth)
    elif isinstance(v, (bytes, bytearray)):
        print(f"{pad}{name}: bin[{len(v)}]")
    elif isinstance(v, str):
        print(f"{pad}{name}: {v[:60]!r}")
    else:
        print(f"{pad}{name}: {v!r}")


def main():
    data = open(sys.argv[1], "rb").read()
    max_depth = int(sys.argv[2]) if len(sys.argv) > 2 else 6
    value, end = decode(data, 0)
    print(f"decoded {end} of {len(data)} bytes")
    show(value, "root", 0, max_depth)


if __name__ == "__main__":
    main()
