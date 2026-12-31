#!/usr/bin/env python3
# Copyright (c) 2026 Arctic2520
# SPDX-License-Identifier: MIT
"""Static repository verifier for StarBridge WS63 Firmware.

Checks without requiring the proprietary HiSilicon WS63 SDK:
1. Every source file referenced in master_controller/CMakeLists.txt and
   remote_node/CMakeLists.txt exists on disk.
2. Every quoted `#include "..."` across master_controller, remote_node,
   common, and third_party resolves either to a file in that target's
   PUBLIC_HEADER directories / relative path or to a known WS63 SDK header.
3. No tracked file contains a UTF-8 BOM or leaked developer machine path.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent

KNOWN_SDK_HEADERS = {
    "app_init.h",
    "cmsis_os2.h",
    "common_def.h",
    "errcode.h",
    "gpio.h",
    "i2c.h",
    "lwip/inet.h",
    "lwip/netifapi.h",
    "lwip/sockets.h",
    "osal_mutex.h",
    "pinctrl.h",
    "platform_core.h",
    "pwm.h",
    "sle_common.h",
    "sle_connection_manager.h",
    "sle_device_discovery.h",
    "sle_errcode.h",
    "sle_ssap_client.h",
    "sle_ssap_server.h",
    "sle_ssap_stru.h",
    "soc_osal.h",
    "td_base.h",
    "td_type.h",
    "tcxo.h",
    "uart.h",
    "wifi_hotspot.h",
    "wifi_hotspot_config.h",
}

STD_C_HEADERS = {
    "assert.h",
    "limits.h",
    "math.h",
    "stdbool.h",
    "stddef.h",
    "stdint.h",
    "stdio.h",
    "stdlib.h",
    "string.h",
}

FORBIDDEN_PATTERNS = [
    re.compile(r"[A-Za-z]:\\Users\\\d+", re.IGNORECASE),
    re.compile(r"D:\\code\\HiSpark_Project", re.IGNORECASE),
]


def parse_cmake_target(target_dir: Path) -> tuple[list[Path], list[Path]]:
    cmake_file = target_dir / "CMakeLists.txt"
    text = cmake_file.read_text(encoding="utf-8")

    variables = {
        "CMAKE_CURRENT_SOURCE_DIR": str(target_dir),
        "STARBRIDGE_COMMON_DIR": str(REPO_ROOT / "common"),
        "STARBRIDGE_THIRD_PARTY_DIR": str(REPO_ROOT / "third_party"),
    }

    def expand(raw: str) -> Path:
        for k, v in variables.items():
            raw = raw.replace(f"${{{k}}}", v)
        return Path(raw).resolve()

    src_match = re.search(r"set\((?:MASTER|REMOTE)_SOURCES\s+(.*?)\)", text, re.S)
    hdr_match = re.search(r"set\(PUBLIC_HEADER\s+(.*?)\s+PARENT_SCOPE\s*\)", text, re.S)
    if not src_match or not hdr_match:
        raise RuntimeError(f"Could not parse SOURCES/PUBLIC_HEADER in {cmake_file}")

    sources = [expand(m) for m in re.findall(r'"([^"]+)"', src_match.group(1))]
    headers = [
        expand(m)
        for m in re.findall(r'"([^"]+)"', hdr_match.group(1))
        if m != "${PUBLIC_HEADER}"
    ]
    return sources, headers


def check_includes(file_path: Path, include_dirs: list[Path], errors: list[str]) -> None:
    text = file_path.read_text(encoding="utf-8")
    for lineno, line in enumerate(text.splitlines(), start=1):
        m = re.match(r'^\s*#\s*include\s+"([^"]+)"', line)
        if not m:
            continue
        inc = m.group(1)
        if inc in KNOWN_SDK_HEADERS or inc in STD_C_HEADERS:
            continue
        if (file_path.parent / inc).is_file():
            continue
        if any((d / inc).is_file() for d in include_dirs):
            continue
        rel = file_path.relative_to(REPO_ROOT)
        errors.append(f"Unresolved #include \"{inc}\" at {rel}:{lineno}")


def main() -> int:
    errors: list[str] = []

    for target_name in ("master_controller", "remote_node"):
        target_dir = REPO_ROOT / target_name
        sources, include_dirs = parse_cmake_target(target_dir)

        for src in sources:
            if not src.is_file():
                errors.append(f"[{target_name}] Missing CMake source file: {src}")
            else:
                check_includes(src, include_dirs, errors)

        for hdr in target_dir.rglob("*.h"):
            check_includes(hdr, include_dirs, errors)

    common_inc = [
        REPO_ROOT / "common",
        REPO_ROOT / "common/drivers",
        REPO_ROOT / "common/protocol",
        REPO_ROOT / "common/json",
        REPO_ROOT / "third_party/bmi270_bosch",
        REPO_ROOT / "master_controller",
    ]
    for hdr in (REPO_ROOT / "common").rglob("*.h"):
        check_includes(hdr, common_inc, errors)

    # Hygiene checks across all files in repo
    for path in REPO_ROOT.rglob("*"):
        if not path.is_file() or ".git" in path.parts:
            continue
        if path.suffix.lower() in {".c", ".h", ".md", ".py", ".txt", ".yml", ".yaml", ""}:
            raw = path.read_bytes()
            rel = path.relative_to(REPO_ROOT)
            if raw.startswith(b"\xef\xbb\xbf"):
                errors.append(f"UTF-8 BOM found in {rel}")
            text = raw.decode("utf-8", errors="replace")
            if path.name != "verify_repo.py":
                for pat in FORBIDDEN_PATTERNS:
                    if pat.search(text):
                        errors.append(f"Personal local path pattern '{pat.pattern}' found in {rel}")

    if errors:
        print("Repository verification FAILED:", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    print("Repository verification PASSED (CMake sources, #include graph, BOM & path hygiene).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
