#!/usr/bin/env python3
"""Compile the Tears of the Kingdom Purah Pad native module for Android ARM64."""

import glob
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MODULES_DIR = ROOT / "native" / "modules"
PACKAGE_DIR = ROOT / "packages" / "TearsOfTheKingdomPurahPad"
OUT_SO = PACKAGE_DIR / "dualscreen" / "modules" / "android-arm64-v8a" / "0100F2C0115B6000.so"
EXPORTS_FILE = MODULES_DIR / "totk_purahpad.exports"


def find_eden_root() -> Path:
    env = os.environ.get("EDEN_SOURCE_ROOT")
    if env and Path(env).is_dir():
        return Path(env)
    sibling = ROOT.parent / "eden-duo"
    if sibling.is_dir():
        return sibling
    raise RuntimeError("Set EDEN_SOURCE_ROOT to your eden-duo checkout.")


def find_ndk_bin() -> Path:
    ndk = os.environ.get("ANDROID_NDK_HOME") or os.environ.get("ANDROID_NDK_ROOT")
    if not ndk:
        sdk = os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT")
        if not sdk:
            local_sdk = Path.home() / "AppData" / "Local" / "Android" / "Sdk"
            if local_sdk.is_dir():
                sdk = str(local_sdk)
        if sdk:
            ndks = sorted(glob.glob(str(Path(sdk) / "ndk" / "*")))
            if ndks:
                ndk = ndks[-1]
    if not ndk:
        raise RuntimeError("Set ANDROID_NDK_HOME to your Android NDK directory.")
    bins = glob.glob(str(Path(ndk) / "toolchains" / "llvm" / "prebuilt" / "*" / "bin"))
    if not bins:
        raise RuntimeError(f"Could not find LLVM toolchain bin under {ndk}")
    return Path(bins[0])


def main():
    eden_root = find_eden_root()
    ndk_bin = find_ndk_bin()
    exe = ".exe" if os.name == "nt" else ""
    clang = str(ndk_bin / f"clang{exe}")
    clangxx = str(ndk_bin / f"clang++{exe}")
    strip = str(ndk_bin / f"llvm-strip{exe}")

    eden_src = eden_root / "src"
    bc_decoder_dir = eden_root / "externals" / "bc_decoder"
    zstd_lib = eden_root / ".cache" / "cpm" / "zstd" / "1.5.6" / "lib"

    OUT_SO.parent.mkdir(parents=True, exist_ok=True)
    EXPORTS_FILE.write_text(
        "{\n    global:\n        eden_dsmod_get_module;\n        eden_dsmod_get_extensions;\n        eden_dsmod_get_font_extensions;\n    local:\n        *;\n};\n",
        encoding="utf-8",
    )

    c_files = [
        zstd_lib / "common" / "entropy_common.c",
        zstd_lib / "common" / "error_private.c",
        zstd_lib / "common" / "fse_decompress.c",
        zstd_lib / "common" / "xxhash.c",
        zstd_lib / "common" / "zstd_common.c",
        zstd_lib / "decompress" / "huf_decompress.c",
        zstd_lib / "decompress" / "zstd_ddict.c",
        zstd_lib / "decompress" / "zstd_decompress.c",
        zstd_lib / "decompress" / "zstd_decompress_block.c",
    ]
    cpp_files = [
        bc_decoder_dir / "bc_decoder.cpp",
        MODULES_DIR / "totk_assets.cpp",
        MODULES_DIR / "totk_purahpad.cpp",
    ]

    obj_dir = ROOT / "build_totk_purahpad_obj"
    obj_dir.mkdir(parents=True, exist_ok=True)
    obj_files = []

    for cf in c_files:
        obj = obj_dir / f"{cf.stem}.o"
        obj_files.append(str(obj))
        subprocess.check_call([
            clang, "-target", "aarch64-linux-android28", "-c", str(cf), "-o", str(obj),
            "-O3", "-fPIC", "-DANDROID", "-D__ANDROID__",
            "-DXXH_NAMESPACE=TOTK_", "-DZSTD_DISABLE_ASM=1",
            f"-I{zstd_lib / 'common'}", f"-I{zstd_lib}",
        ])

    for cppf in cpp_files:
        obj = obj_dir / f"{cppf.stem}.o"
        obj_files.append(str(obj))
        subprocess.check_call([
            clangxx, "-target", "aarch64-linux-android28", "-c", str(cppf), "-o", str(obj),
            "-O3", "-std=c++20", "-fPIC", "-fvisibility=hidden", "-fvisibility-inlines-hidden",
            "-DANDROID", "-D__ANDROID__", "-DXXH_NAMESPACE=TOTK_", "-DZSTD_DISABLE_ASM=1",
            f"-I{MODULES_DIR}", f"-I{eden_src}", f"-I{bc_decoder_dir}",
            f"-I{zstd_lib / 'common'}", f"-I{zstd_lib}",
        ])

    subprocess.check_call([
        clangxx, "-target", "aarch64-linux-android28", "-shared", "-o", str(OUT_SO),
        *obj_files, "-static-libstdc++", "-llog", "-lm",
        f"-Wl,--version-script={EXPORTS_FILE}", "-Wl,-s",
    ])
    subprocess.check_call([strip, "--strip-unneeded", str(OUT_SO)])
    print(f"SUCCESS: Built {OUT_SO} ({OUT_SO.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
