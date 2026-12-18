"""Build a Peanuts Native helper for the exact local Sea of Stars main NSO."""
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

import lz4.block

HOOK = 0x2417580
EXPECTED = bytes.fromhex("08c84139")


def compile_plan(root, main_nso, toolchain, title, build):
    raw = main_nso.read_bytes()
    if raw[:4] != b"NSO0" or raw[0x40:0x60].hex().upper() != build:
        raise ValueError("The game build does not match the helper")
    flags = struct.unpack_from("<I", raw, 12)[0]
    segments = [struct.unpack_from("<III", raw, x) for x in (0x10, 0x20, 0x30)]
    offset, location, size = segments[0]
    packed = struct.unpack_from("<I", raw, 0x60)[0]
    code = lz4.block.decompress(raw[offset:offset + packed], uncompressed_size=size) if flags & 1 else raw[offset:offset + size]
    if location or code[HOOK:HOOK + 4] != EXPECTED:
        raise ValueError("RPGCamera.LateUpdate does not match")

    def run(tool, *args):
        executable = tool + (".exe" if os.name == "nt" else "")
        return subprocess.check_output([str(toolchain / executable), *map(str, args)], text=True)

    with tempfile.TemporaryDirectory(dir=root, prefix="touch-build-") as tmp:
        tmp = Path(tmp)
        script, obj, elf, binary = (tmp / name for name in ("helper.ld", "helper.o", "helper.elf", "helper.bin"))
        script.write_text(
            "SECTIONS { . = 0; .text : { *(.text.entry) *(.text*) *(.rodata*) . = ALIGN(4); } "
            "/DISCARD/ : { *(.eh_frame*) *(.note*) *(.comment) } }", encoding="ascii")
        run("clang", "--target=aarch64-none-elf", "-O2", "-ffreestanding", "-fno-builtin",
            "-fno-jump-tables", "-fno-stack-protector", "-fno-unwind-tables",
            "-fno-asynchronous-unwind-tables", "-mgeneral-regs-only", "-ffixed-x18",
            "-Wall", "-Wextra", "-Werror", "-c", root / "touch_guest.c", "-o", obj)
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
            raise ValueError(f"Word {word:08x} is rejected by the Peanuts helper validator")

    def reloc(at, kind, target, addend=0):
        return dict(offset=at, kind=kind, target=target, addend=addend)

    relocs = []
    for symbol, target in (("touch_mailbox", "mailbox"), ("touch_main", "main")):
        at = syms[symbol]
        relocs.extend((reloc(at, "aarch64_adrp", target), reloc(at + 4, "aarch64_add_lo12", target)))
    relocs.append(reloc(syms["touch_resume"], "aarch64_branch26", "main", HOOK + 4))

    return json.dumps(dict(
        format=2, title_id=title, build_id=build, module="main",
        layout=dict(segments=[dict(location=pos, size=length) for _, pos, length in segments],
                    bss_size=struct.unpack_from("<I", raw, 0x3c)[0]),
        mailbox_size=768, mailbox_epoch_offset=4,
        patches=[dict(offset=HOOK, expected=EXPECTED.hex(), replacement="00000014",
                      relocations=[reloc(0, "aarch64_branch26", "code")])],
        payloads=[], guest_code=dict(bytes=code.hex(), relocations=relocs)), indent=2)
