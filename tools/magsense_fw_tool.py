#!/usr/bin/env python3
"""
MagSense / Megnito Rev 2.0 Firmware Packaging, Signing & USB CDC Flashing Tool.

Supports:
  1. Packaging raw STM32G431CB app binaries (`firmware.bin` linked at 0x08008A00)
     into verified `.msfw` containers with target device ID, board ID, bounds,
     SHA-256 digest, and optional RFC 8032 Ed25519 signature.
  2. Generating merged factory `.hex` images (Bootloader + Signed Header + App + Commit Trailer)
     for single-step SWD programming via ST-LINK or Segger J-Link.
  3. Flashing over native USB CDC Serial (`#BOOTLD` handoff from running app -> Bootloader CDC
     -> chunked CRC-32 verified Flash programming -> full readback SHA-256 + signature commit).
  4. Inspecting bootloader status (`RDP`, `WRP`, `DEVMODE`, `APP`), toggling DevMode,
     and locking bootloader Write Protection (`WRP1AR`).

License: MIT
"""

from __future__ import annotations

import argparse
import hashlib
import os
import struct
import sys
import time
import zlib
from pathlib import Path

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey
from cryptography.hazmat.primitives import serialization
from intelhex import IntelHex
import serial
import serial.tools.list_ports

FLASH_BASE          = 0x08000000
BOOTLOADER_SIZE     = 0x00008000  # 32 KB (Pages 0..15)
BOOT_CONFIG_ADDR    = 0x08008000  # Page 16
APP_HEADER_ADDR     = 0x08008800  # 512 bytes
APP_VECTOR_ADDR     = 0x08008A00  # VTOR (512-byte aligned)
APP_COMMIT_ADDR     = 0x0801F800  # Page 63
APP_MAX_SIZE        = APP_COMMIT_ADDR - APP_VECTOR_ADDR  # 93,696 bytes
APP_MIN_SIZE        = 256

EXPECTED_MCU_DEV_ID = 0x0468
EXPECTED_BOARD_ID   = 0x0200
APP_HEADER_MAGIC    = 0x4D474657  # "MGFW"
APP_HEADER_VERSION  = 1
COMMIT_MAGIC        = 0x4D475343  # "MGSC"

FLAG_OFFICIAL_SIGNED = 1 << 0
FLAG_CUSTOM_DEV      = 1 << 1

HEADER_SIGNED_FMT = "<IHHHHHHHHIII32s"  # 64 bytes signed region [0..63]
HEADER_FULL_FMT   = "<IHHHHHHHHIII32s64s380sI"  # 512 bytes total
COMMIT_FMT        = "<IIII32sI12s"  # 64 bytes total


def parse_version(ver_str: str) -> tuple[int, int, int]:
    parts = [int(p) for p in ver_str.strip().lstrip("v").split(".")]
    while len(parts) < 3:
        parts.append(0)
    return parts[0], parts[1], parts[2]


def build_signed_header(
    app_bytes: bytes,
    version: str = "2.0.0",
    signing_key_path: Path | None = None,
    mcu_id: int = EXPECTED_MCU_DEV_ID,
    board_id: int = EXPECTED_BOARD_ID,
) -> tuple[bytes, bytes]:
    if len(app_bytes) < APP_MIN_SIZE or len(app_bytes) > APP_MAX_SIZE:
        raise ValueError(
            f"Firmware size {len(app_bytes)} bytes out of valid range [{APP_MIN_SIZE}, {APP_MAX_SIZE}]"
        )

    sp, reset = struct.unpack_from("<II", app_bytes, 0)
    if not (0x20000400 <= sp <= 0x20008000) or (sp & 3) != 0:
        raise ValueError(f"Invalid vector table initial SP: 0x{sp:08X} (must be in STM32G431 SRAM)")
    reset_thumb = reset & ~1
    if (reset & 1) == 0 or not (APP_VECTOR_ADDR <= reset_thumb < APP_VECTOR_ADDR + len(app_bytes)):
        raise ValueError(
            f"Invalid Reset_Handler vector: 0x{reset:08X} "
            f"(app must be linked at 0x{APP_VECTOR_ADDR:08X})"
        )

    sha256_digest = hashlib.sha256(app_bytes).digest()
    maj, mino, pat = parse_version(version)
    flags = FLAG_OFFICIAL_SIGNED if signing_key_path else FLAG_CUSTOM_DEV

    signed_region = struct.pack(
        HEADER_SIGNED_FMT,
        APP_HEADER_MAGIC,
        APP_HEADER_VERSION,
        mcu_id,
        board_id,
        flags,
        maj,
        mino,
        pat,
        0,
        APP_VECTOR_ADDR,
        len(app_bytes),
        int(time.time()),
        sha256_digest,
    )
    assert len(signed_region) == 64

    if signing_key_path is not None:
        priv = serialization.load_pem_private_key(signing_key_path.read_bytes(), password=None)
        if not isinstance(priv, Ed25519PrivateKey):
            raise TypeError("Signing key must be an Ed25519 private key")
        signature = priv.sign(signed_region)
    else:
        signature = b"\x00" * 64

    reserved = b"\x00" * 380
    hdr_wo_crc = signed_region + signature + reserved
    hdr_crc = zlib.crc32(hdr_wo_crc) & 0xFFFFFFFF
    full_header = hdr_wo_crc + struct.pack("<I", hdr_crc)
    assert len(full_header) == 512
    return full_header, sha256_digest


def build_commit_trailer(app_size: int, sha256_digest: bytes, signed: bool) -> bytes:
    commit_flags = 1 if signed else 2
    head = struct.pack("<IIII32s", COMMIT_MAGIC, app_size, commit_flags, 0, sha256_digest)
    crc = zlib.crc32(head) & 0xFFFFFFFF
    trailer = head + struct.pack("<I12s", crc, b"\x00" * 12)
    assert len(trailer) == 64
    return trailer


def cmd_pack(args: argparse.Namespace) -> int:
    app_bin = Path(args.app_bin).read_bytes()
    key_path = Path(args.key) if args.key else None
    hdr, digest = build_signed_header(app_bin, args.version, key_path)
    package = hdr + app_bin
    out_path = Path(args.out)
    out_path.write_bytes(package)
    print(f"[OK] Packed {out_path} ({len(package)} B total: 512 B header + {len(app_bin)} B app)")
    print(f"     SHA-256 : {digest.hex()}")
    print(f"     Signed  : {'YES (Ed25519)' if key_path else 'NO (unsigned DevMode build)'}")
    return 0


def cmd_factory_hex(args: argparse.Namespace) -> int:
    boot_bin = Path(args.boot_bin).read_bytes()
    if len(boot_bin) > BOOTLOADER_SIZE:
        raise ValueError(f"Bootloader {len(boot_bin)} B exceeds {BOOTLOADER_SIZE} B allocation")
    app_bin = Path(args.app_bin).read_bytes()
    key_path = Path(args.key) if args.key else None
    hdr, digest = build_signed_header(app_bin, args.version, key_path)
    trailer = build_commit_trailer(len(app_bin), digest, key_path is not None)

    ih = IntelHex()
    ih.frombytes(boot_bin, offset=FLASH_BASE)
    ih.frombytes(hdr, offset=APP_HEADER_ADDR)
    ih.frombytes(app_bin, offset=APP_VECTOR_ADDR)
    ih.frombytes(trailer, offset=APP_COMMIT_ADDR)
    ih.write_hex_file(args.out)
    print(f"[OK] Wrote merged factory image: {args.out}")
    print(f"     Bootloader : 0x{FLASH_BASE:08X} ({len(boot_bin)} B)")
    print(f"     AppHeader  : 0x{APP_HEADER_ADDR:08X} (512 B)")
    print(f"     AppVector  : 0x{APP_VECTOR_ADDR:08X} ({len(app_bin)} B)")
    print(f"     Commit     : 0x{APP_COMMIT_ADDR:08X} (64 B)")
    print(f"     SHA-256    : {digest.hex()}")
    return 0


def open_cdc_bootloader(port_name: str | None) -> serial.Serial:
    def find_port() -> str | None:
        if port_name:
            return port_name
        for p in serial.tools.list_ports.comports():
            if "0483" in p.hwid and "5740" in p.hwid:
                return p.device
        return None

    dev = find_port()
    if not dev:
        raise RuntimeError("No STM32 USB CDC port (VID:0483 PID:5740) found")

    ser = serial.Serial(dev, 115200, timeout=1.0)
    ser.dtr = True
    time.sleep(0.15)
    ser.reset_input_buffer()

    ser.write(b"INFO\n")
    time.sleep(0.15)
    resp = ser.read(512).decode(errors="replace")
    if "OK MGBOOT" in resp:
        return ser

    # Running app detected: pause streaming cleanly then send isolated #BOOTLD request
    print(f"[INFO] Running application on {dev}; requesting transition to Secure Bootloader...")
    ser.write(b"P\n")
    time.sleep(0.1)
    ser.reset_input_buffer()
    ser.write(b"#BOOTLD\n")
    time.sleep(0.25)
    ser.close()

    # Wait for USB re-enumeration after SE0 reset
    deadline = time.time() + 8.0
    while time.time() < deadline:
        time.sleep(0.4)
        cand = find_port()
        if not cand:
            continue
        try:
            s2 = serial.Serial(cand, 115200, timeout=1.5)
            s2.dtr = True
            time.sleep(0.15)
            s2.reset_input_buffer()
            s2.write(b"INFO\n")
            time.sleep(0.15)
            r2 = s2.read(512).decode(errors="replace")
            if "OK MGBOOT" in r2:
                return s2
            s2.close()
        except serial.SerialException:
            pass
    raise RuntimeError("Timed out waiting for MagSense Secure Bootloader USB CDC enumeration")


def send_cmd(ser: serial.Serial, cmd: str, expected_prefix: str = "OK", timeout_s: float = 4.0) -> str:
    ser.reset_input_buffer()
    ser.write((cmd + "\n").encode())
    ser.flush()
    deadline = time.time() + timeout_s
    buf = b""
    while time.time() < deadline:
        chunk = ser.read_until(b"\n")
        if chunk:
            buf += chunk
            line = chunk.decode(errors="replace").strip()
            if line.startswith("ERR "):
                raise RuntimeError(f"Bootloader rejected '{cmd}': {line}")
            if line.startswith(expected_prefix):
                return line
    raise TimeoutError(f"Bootloader timeout waiting for '{cmd}' (got {buf!r})")


def cmd_cdc_info(args: argparse.Namespace) -> int:
    ser = open_cdc_bootloader(args.port)
    try:
        print(send_cmd(ser, "INFO"))
    finally:
        ser.close()
    return 0


def cmd_cdc_flash(args: argparse.Namespace) -> int:
    pkg = Path(args.package).read_bytes()
    if len(pkg) < 512 + APP_MIN_SIZE:
        raise ValueError("Invalid .msfw package (too small)")
    hdr = pkg[:512]
    app = pkg[512:]
    magic, ver, mcu, brd, flags, _, _, _, _, load_addr, img_size, _, sha = struct.unpack_from(
        HEADER_SIGNED_FMT, hdr, 0
    )
    if magic != APP_HEADER_MAGIC or img_size != len(app):
        raise ValueError("Corrupt .msfw package header/length mismatch")

    ser = open_cdc_bootloader(args.port)
    try:
        info = send_cmd(ser, "INFO")
        print(f"[BOOT] {info}")
        send_cmd(ser, "BEGIN", "OK SEND_HDR")
        ser.write(hdr)
        ser.flush()
        # Erasing up to 46 x 2 KB Flash pages + Ed25519 verify can take ~1.0-1.5 s
        old_to = ser.timeout
        ser.timeout = 5.0
        ready = ser.read_until(b"\n").decode(errors="replace").strip()
        ser.timeout = old_to
        if not ready.startswith("OK READY"):
            raise RuntimeError(f"Header rejected: {ready!r}")
        print(f"[ERASE] {ready}")

        chunk_size = 512
        offset = 0
        while offset < len(app):
            part = app[offset : offset + chunk_size]
            crc = zlib.crc32(part) & 0xFFFFFFFF
            send_cmd(ser, f"WRITE {offset} {len(part)} {crc:08X}", "OK SEND_DATA")
            ser.write(part)
            ser.flush()
            ack = ser.read_until(b"\n").decode(errors="replace").strip()
            if not ack.startswith("OK "):
                raise RuntimeError(f"Write failed at offset {offset}: {ack}")
            offset += len(part)
            pct = (offset * 100) // len(app)
            print(f"\r[FLASH] {offset}/{len(app)} B ({pct}%)", end="", flush=True)
        print()

        commit_ack = send_cmd(ser, "COMMIT", "OK COMMITTED", timeout_s=6.0)
        print(f"[VERIFY] {commit_ack} (SHA-256={sha.hex()[:16]}...)")
        if not args.no_boot:
            print(send_cmd(ser, "BOOT", "OK BOOTING"))
    finally:
        ser.close()
    return 0


def cmd_cdc_devmode(args: argparse.Namespace) -> int:
    ser = open_cdc_bootloader(args.port)
    try:
        print(send_cmd(ser, f"DEVMODE {1 if args.enable else 0}"))
    finally:
        ser.close()
    return 0


def cmd_cdc_lockwrp(args: argparse.Namespace) -> int:
    ser = open_cdc_bootloader(args.port)
    try:
        print(send_cmd(ser, "LOCKWRP", "OK LOCKING_WRP"))
    finally:
        ser.close()
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="MagSense Secure Bootloader & Firmware Tool")
    sub = parser.add_subparsers(dest="subcmd", required=True)

    p_pack = sub.add_parser("pack", help="Package and optionally Ed25519-sign firmware.bin -> .msfw")
    p_pack.add_argument("app_bin", help="Input app binary linked at 0x08008A00")
    p_pack.add_argument("--out", required=True, help="Output .msfw package")
    p_pack.add_argument("--version", default="2.0.0", help="Semantic version X.Y.Z")
    p_pack.add_argument("--key", help="Ed25519 PEM private key (omit for unsigned dev build)")
    p_pack.set_defaults(func=cmd_pack)

    p_hex = sub.add_parser("factory-hex", help="Merge bootloader + signed app + commit trailer -> .hex")
    p_hex.add_argument("--boot-bin", required=True)
    p_hex.add_argument("--app-bin", required=True)
    p_hex.add_argument("--out", required=True)
    p_hex.add_argument("--version", default="2.0.0")
    p_hex.add_argument("--key", help="Ed25519 PEM private key")
    p_hex.set_defaults(func=cmd_factory_hex)

    p_info = sub.add_parser("info", help="Query bootloader status over USB CDC")
    p_info.add_argument("--port", help="Serial COM port (auto-detects VID:0483 PID:5740 if omitted)")
    p_info.set_defaults(func=cmd_cdc_info)

    p_flash = sub.add_parser("flash", help="Upload verified .msfw package over USB CDC")
    p_flash.add_argument("package", help="Input .msfw package")
    p_flash.add_argument("--port", help="Serial COM port")
    p_flash.add_argument("--no-boot", action="store_true", help="Stay in bootloader after commit")
    p_flash.set_defaults(func=cmd_cdc_flash)

    p_dev = sub.add_parser("devmode", help="Enable/disable unsigned DevMode (enabling requires holding S1/PB10)")
    p_dev.add_argument("--port", help="Serial COM port")
    p_dev.add_argument("--enable", type=int, choices=[0, 1], required=True)
    p_dev.set_defaults(func=cmd_cdc_devmode)

    p_wrp = sub.add_parser("lock-wrp", help="Enable hardware WRP write protection over bootloader pages 0..15")
    p_wrp.add_argument("--port", help="Serial COM port")
    p_wrp.set_defaults(func=cmd_cdc_lockwrp)

    args = parser.parse_args()
    try:
        return args.func(args)
    except Exception as exc:
        print(f"[ERROR] {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
