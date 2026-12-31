#!/usr/bin/env python3
# Copyright (c) 2026 Arctic2520
# SPDX-License-Identifier: MIT
"""Integrate StarBridge WS63 Firmware into a HiSilicon WS63 SDK tree.

Usage:
    python scripts/install_to_ws63_sdk.py --sdk-src D:/code/HiSpark_Project/fbb_ws63/src
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent

MAPPINGS = [
    ("master_controller", "total_control"),
    ("remote_node", "peripheral_LED"),
    ("common", "starbridge_common"),
    ("third_party", "starbridge_third_party"),
]

CMAKE_SNIPPET = """
if(DEFINED CONFIG_ENABLE_TOTAL_CONTROL)
    add_subdirectory_if_exist(total_control)
endif()
if(DEFINED CONFIG_ENABLE_PERIPHERAL_LED)
    add_subdirectory_if_exist(peripheral_LED)
endif()
"""

KCONFIG_SNIPPET = """
config ENABLE_TOTAL_CONTROL
    bool
    prompt "Enable StarBridge total_control (WS63 Master Controller)."
    default n
    depends on SAMPLE_ENABLE

if ENABLE_TOTAL_CONTROL
osource "application/samples/total_control/Kconfig"
endif

config ENABLE_PERIPHERAL_LED
    bool
    prompt "Enable StarBridge peripheral_LED (WS63 Remote Light Node)."
    default n
    depends on SAMPLE_ENABLE

if ENABLE_PERIPHERAL_LED
osource "application/samples/peripheral_LED/Kconfig"
endif
"""


def sync_dir(src: Path, dst: Path, mode: str) -> None:
    if dst.is_symlink() or (dst.exists() and mode == "link"):
        if dst.is_dir() and not dst.is_symlink():
            shutil.rmtree(dst)
        else:
            dst.unlink()
    elif dst.exists():
        shutil.rmtree(dst)

    if mode == "copy":
        shutil.copytree(src, dst)
        print(f"[COPY] {src.name} -> {dst}")
        return

    try:
        os.symlink(src, dst, target_is_directory=True)
        print(f"[SYMLINK] {src.name} -> {dst}")
    except OSError:
        if os.name == "nt":
            subprocess.run(["cmd", "/c", "mklink", "/J", str(dst), str(src)], check=True)
            print(f"[JUNCTION] {src.name} -> {dst}")
        else:
            raise


def patch_samples_cmake(cmake_path: Path) -> None:
    text = cmake_path.read_text(encoding="utf-8")
    if "CONFIG_ENABLE_TOTAL_CONTROL" in text and "CONFIG_ENABLE_PERIPHERAL_LED" in text:
        print(f"[OK] {cmake_path} already registers total_control & peripheral_LED.")
        return

    anchor = "add_subdirectory_if_exist(custom)"
    if anchor in text:
        text = text.replace(anchor, CMAKE_SNIPPET.strip() + "\n\n" + anchor, 1)
    else:
        text += "\n" + CMAKE_SNIPPET
    cmake_path.write_text(text, encoding="utf-8")
    print(f"[PATCHED] Registered StarBridge targets in {cmake_path}")


def patch_samples_kconfig(kconfig_path: Path) -> None:
    text = kconfig_path.read_text(encoding="utf-8")
    if "ENABLE_TOTAL_CONTROL" in text and "ENABLE_PERIPHERAL_LED" in text:
        print(f"[OK] {kconfig_path} already defines ENABLE_TOTAL_CONTROL & ENABLE_PERIPHERAL_LED.")
        return

    text = text.rstrip() + "\n\n" + KCONFIG_SNIPPET.strip() + "\n"
    kconfig_path.write_text(text, encoding="utf-8")
    print(f"[PATCHED] Appended StarBridge menuconfig entries to {kconfig_path}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Install StarBridge WS63 Firmware into WS63 SDK.")
    parser.add_argument("--sdk-src", required=True, type=Path,
                        help="Path to WS63 SDK 'src' directory (containing application/samples)")
    parser.add_argument("--mode", choices=("copy", "link"), default="copy",
                        help="Copy files or create directory symlinks/junctions (default: copy)")
    args = parser.parse_args()

    samples_dir = args.sdk_src.resolve() / "application" / "samples"
    if not (samples_dir / "CMakeLists.txt").is_file():
        print(f"ERROR: '{samples_dir / 'CMakeLists.txt'}' not found. Check --sdk-src.", file=sys.stderr)
        return 1

    for repo_sub, sdk_sub in MAPPINGS:
        sync_dir(REPO_ROOT / repo_sub, samples_dir / sdk_sub, args.mode)

    patch_samples_cmake(samples_dir / "CMakeLists.txt")
    patch_samples_kconfig(samples_dir / "Kconfig")
    print("\nDone! Enable 'total_control' or 'peripheral_LED' under Sample Configuration in HiSpark Studio.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
