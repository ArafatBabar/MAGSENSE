#!/usr/bin/env python3
"""
MagSense / Megnito Rev 2.0 — SWD Bootloader Option-Byte & Recovery Tool (STM32G431CB).

Supports Segger J-Link directly (and prints equivalent ST-LINK / OpenOCD commands)
for inspecting RDP Level 0, locking bootloader WRP1AR (Pages 0..15), clearing WRP1AR
during open-source bootloader recovery, and flashing factory merged .hex images.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
import re

JLINK_DEFAULT = r"C:\Users\babar\.platformio\packages\tool-jlink\JLink.exe"

FLASH_KEYR    = 0x40022008
FLASH_OPTKEYR = 0x4002200C
FLASH_SR      = 0x40022010
FLASH_CR      = 0x40022014
FLASH_OPTR    = 0x40022020
FLASH_WRP1AR  = 0x4002202C

KEY1     = 0x45670123
KEY2     = 0xCDEF89AB
OPTKEY1  = 0x08192A3B
OPTKEY2  = 0x4C5D6E7F

FLASH_CR_OPTSTRT    = 1 << 17
FLASH_CR_OBL_LAUNCH = 1 << 27


def run_jlink(script_lines: list[str], jlink_exe: str = JLINK_DEFAULT) -> str:
    fd, path = tempfile.mkstemp(suffix=".jlink")
    os.write(fd, ("\n".join(script_lines) + "\n").encode())
    os.close(fd)
    try:
        res = subprocess.run(
            [
                jlink_exe,
                "-Device", "STM32G431CB",
                "-If", "SWD",
                "-Speed", "400",
                "-AutoConnect", "1",
                "-NoGui", "1",
                "-CommanderScript", path,
            ],
            stdin=subprocess.DEVNULL,
            capture_output=True,
            text=True,
            timeout=25,
        )
        if res.returncode != 0:
            raise RuntimeError(f"JLink exited {res.returncode}:\n{res.stdout}\n{res.stderr}")
        return res.stdout
    finally:
        if os.path.exists(path):
            os.remove(path)


def read_option_regs(jlink_exe: str) -> tuple[int, int]:
    out = run_jlink(["h", f"mem32 0x{FLASH_OPTR:08X}, 1", f"mem32 0x{FLASH_WRP1AR:08X}, 1", "g", "exit"], jlink_exe)
    m_optr = re.search(rf"{FLASH_OPTR:08X}\s*=\s*([0-9A-Fa-f]+)", out)
    m_wrp  = re.search(rf"{FLASH_WRP1AR:08X}\s*=\s*([0-9A-Fa-f]+)", out)
    if not m_optr or not m_wrp:
        raise RuntimeError(f"Failed to parse option registers from J-Link output:\n{out}")
    return int(m_optr.group(1), 16), int(m_wrp.group(1), 16)


def print_status(optr: int, wrp1ar: int) -> None:
    rdp = optr & 0xFF
    nswboot0 = (optr >> 26) & 1
    nboot0   = (optr >> 27) & 1
    nboot1   = (optr >> 23) & 1
    wrp_s    = wrp1ar & 0x3F
    wrp_e    = (wrp1ar >> 16) & 0x3F
    locked   = (wrp_s <= 0) and (wrp_e >= 15) and (wrp_s <= wrp_e)
    rdp_str  = "Level 0 (0xAA Open)" if rdp == 0xAA else ("Level 2 (0xCC)" if rdp == 0xCC else f"Level 1 (0x{rdp:02X})")
    print(f"FLASH->OPTR   = 0x{optr:08X} | RDP={rdp_str} nSWBOOT0={nswboot0} nBOOT0={nboot0} nBOOT1={nboot1}")
    print(f"FLASH->WRP1AR = 0x{wrp1ar:08X} | start={wrp_s} end={wrp_e} -> Bootloader WRP={'LOCKED' if locked else 'UNLOCKED'}")


def program_wrp1ar(start_page: int, end_page: int, jlink_exe: str) -> None:
    val = ((end_page & 0x3F) << 16) | (start_page & 0x3F)
    cmds = [
        "h",
        f"w4 0x{FLASH_SR:08X}, 0x0000C3FB",  # Clear any pending Flash error flags
        f"w4 0x{FLASH_KEYR:08X}, 0x{KEY1:08X}",
        f"w4 0x{FLASH_KEYR:08X}, 0x{KEY2:08X}",
        f"w4 0x{FLASH_OPTKEYR:08X}, 0x{OPTKEY1:08X}",
        f"w4 0x{FLASH_OPTKEYR:08X}, 0x{OPTKEY2:08X}",
        f"w4 0x{FLASH_WRP1AR:08X}, 0x{val:08X}",
        f"w4 0x{FLASH_CR:08X}, 0x{FLASH_CR_OPTSTRT:08X}",
        "sleep 150",
        f"w4 0x{FLASH_CR:08X}, 0x{FLASH_CR_OBL_LAUNCH:08X}",
        "exit",
    ]
    run_jlink(cmds, jlink_exe)


def main() -> int:
    ap = argparse.ArgumentParser(description="MagSense SWD Bootloader Option-Byte & Factory Flash Tool")
    ap.add_argument("--jlink", default=JLINK_DEFAULT)
    ap.add_argument("--status", action="store_true", help="Inspect live RDP and WRP option bytes")
    ap.add_argument("--lock", action="store_true", help="Protect bootloader pages 0..15 via WRP1AR")
    ap.add_argument("--unlock", action="store_true", help="Clear WRP1AR for bootloader recovery")
    ap.add_argument("--flash-hex", help="Unlock WRP -> program merged factory .hex -> lock WRP(0..15) -> reset")
    args = ap.parse_args()

    try:
        if args.flash_hex:
            optr, wrp = read_option_regs(args.jlink)
            if (wrp & 0x3F) <= ((wrp >> 16) & 0x3F):
                print("[SWD] Clearing WRP1AR before bootloader flash...")
                program_wrp1ar(0x3F, 0x00, args.jlink)
            print(f"[SWD] Programming {args.flash_hex}...")
            out = run_jlink(["h", f'loadfile "{args.flash_hex}"', "r", "sleep 200", "g", "exit"], args.jlink)
            if "Error" in out or "FAILED" in out:
                raise RuntimeError(out)
            print("[SWD] Locking bootloader WRP1AR (Pages 0..15)...")
            program_wrp1ar(0, 15, args.jlink)
            optr, wrp = read_option_regs(args.jlink)
            print_status(optr, wrp)
            return 0

        if args.unlock:
            program_wrp1ar(0x3F, 0x00, args.jlink)
        elif args.lock:
            program_wrp1ar(0, 15, args.jlink)

        optr, wrp = read_option_regs(args.jlink)
        print_status(optr, wrp)
        return 0
    except Exception as exc:
        print(f"[ERROR] {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
