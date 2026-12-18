"""Build the format-2 load plan of the Sea of Stars guest helper for one exact main NSO.

The player's own executable is read, never shipped: its header gives the layout and its text
segment is checked for the hooked instruction. The plan is what mod_load_plan.cpp parses.
"""
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

HOOK = 0x2417580
EXPECTED = bytes.fromhex("08c84139")
# A whole page: Eden Duo refuses a mailbox size that is not page aligned. touch_abi.h agrees.
MAILBOX_SIZE = 4096


def nso_layout(main_nso, build):
    """The layout the load plan expects, read from the player's main NSO after checking the hook."""
    import lz4.block

    raw = main_nso.read_bytes()
    if raw[:4] != b"NSO0" or raw[0x40:0x60].hex().upper() != build:
        raise ValueError("The game build does not match the helper")
    flags = struct.unpack_from("<I", raw, 12)[0]
    segments = [struct.unpack_from("<III", raw, x) for x in (0x10, 0x20, 0x30)]
    offset, location, size = segments[0]
    packed = struct.unpack_from("<I", raw, 0x60)[0]
    text = lz4.block.decompress(raw[offset:offset + packed], uncompressed_size=size) if flags & 1 else raw[offset:offset + size]
    if location or text[HOOK:HOOK + 4] != EXPECTED:
        raise ValueError("RPGCamera.LateUpdate does not match")
    return dict(segments=[dict(location=pos, size=length) for _, pos, length in segments],
                bss_size=struct.unpack_from("<I", raw, 0x3c)[0])


def check_layout(layout):
    segments = layout.get("segments") if isinstance(layout, dict) else None
    if (not isinstance(segments, list) or len(segments) != 3 or segments[0].get("location") != 0 or
            not all(isinstance(s.get(k), int) and 0 <= s[k] < 1 << 32
                    for s in segments for k in ("location", "size")) or
            not isinstance(layout.get("bss_size"), int) or not 0 <= layout["bss_size"] < 1 << 32 or
            segments[0]["size"] < HOOK + 4):
        raise ValueError("The layout needs three segments (text at 0) and bss_size, as 32-bit numbers")
    return dict(segments=[dict(location=s["location"], size=s["size"]) for s in segments],
                bss_size=layout["bss_size"])


def compile_plan(source, layout, toolchain, title, build):
    layout = check_layout(layout)

    def run(tool, *args):
        executable = tool + (".exe" if os.name == "nt" else "")
        return subprocess.check_output([str(toolchain / executable), *map(str, args)], text=True)

    with tempfile.TemporaryDirectory(prefix="touch-build-") as tmp:
        tmp = Path(tmp)
        script, obj, elf, binary = (tmp / name for name in ("helper.ld", "helper.o", "helper.elf", "helper.bin"))
        script.write_text(
            "SECTIONS { . = 0; .text : { *(.text.entry) *(.text*) *(.rodata*) . = ALIGN(4); } "
            "/DISCARD/ : { *(.eh_frame*) *(.note*) *(.comment) } }", encoding="ascii")
        run("clang", "--target=aarch64-none-elf", "-O2", "-ffreestanding", "-fno-builtin",
            "-fno-jump-tables", "-fno-stack-protector", "-fno-unwind-tables",
            "-fno-asynchronous-unwind-tables", "-mgeneral-regs-only", "-ffixed-x18",
            "-Wall", "-Wextra", "-Werror", "-c", source / "touch_guest.c", "-o", obj)
        run("ld.lld", "-T", script, "--entry=touch_entry", obj, "-o", elf)
        if "There are no relocations" not in run("llvm-readelf", "-r", elf):
            raise ValueError("The helper retains linker relocations")
        syms = {fields[2]: int(fields[0], 16) for line in run("llvm-nm", "--defined-only", elf).splitlines()
                if len(fields := line.split()) == 3}
        if syms["touch_entry"] != 0:
            raise ValueError("Helper entry must be the first word")
        run("llvm-objcopy", "-O", "binary", "--only-section=.text", elf, binary)
        code = binary.read_bytes()

    if len(code) > 32768 or len(code) % 4:
        raise ValueError("Helper code size is unsupported")
    for (word,) in struct.iter_unpack("<I", code):
        if word >> 24 == 0xD4 or (word >> 24 == 0xD5 and word != 0xD503201F):
            raise ValueError(f"Word {word:08x} is rejected by the runtime's guest code check")

    def reloc(at, kind, target, addend=0):
        return dict(offset=at, kind=kind, target=target, addend=addend)

    relocs = []
    for symbol, target in (("touch_mailbox", "mailbox"), ("touch_main", "main")):
        at = syms[symbol]
        relocs.extend((reloc(at, "aarch64_adrp", target), reloc(at + 4, "aarch64_add_lo12", target)))
    relocs.append(reloc(syms["touch_resume"], "aarch64_branch26", "main", HOOK + 4))

    return json.dumps(dict(
        format=2, title_id=title, build_id=build, module="main",
        layout=layout,
        mailbox_size=MAILBOX_SIZE, mailbox_epoch_offset=4,
        patches=[dict(offset=HOOK, expected=EXPECTED.hex(), replacement="00000014",
                      relocations=[reloc(0, "aarch64_branch26", "code")])],
        payloads=[], guest_code=dict(bytes=code.hex(), relocations=relocs)), indent=2)
