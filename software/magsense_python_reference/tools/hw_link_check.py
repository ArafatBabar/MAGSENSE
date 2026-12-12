"""Stage A Hardware Link-Check & Sustained Acquisition Diagnostics CLI for Megnito Rev 2.0.

Usage examples:
  python tools/hw_link_check.py --list-ports
  python tools/hw_link_check.py --port COM9 --rates 50 100 200 400 500 --rate-sec 5
  python tools/hw_link_check.py --soak-sec 120 --rate 100 --save-csv
"""

import argparse
import os
import sys
import time
import numpy as np
from PySide6.QtCore import QCoreApplication

APP_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
if APP_ROOT not in sys.path:
    sys.path.insert(0, APP_ROOT)

from comm.usb_serial_source import UsbSerialSource, decode_hw_flags, list_available_ports
from storage.session_recorder import SessionRecorder

SENSOR_NAMES = ("Center", "Bottom", "Top", "Right", "Left")


def _compute_mcu_timing_stats(frames_rx: list, expected_mask: int) -> dict:
    """Compute MCU-timestamp interval statistics and per-sensor freshness from captured frames."""
    n = len(frames_rx)
    masks = np.array([int(f.active_mask) & 0x1F for f in frames_rx], dtype=np.uint8)
    valid_expected = int(np.sum(masks == (expected_mask & 0x1F))) if n else 0
    zero_mask = int(np.sum(masks == 0)) if n else 0
    partial_mask = n - valid_expected - zero_mask
    if n < 2:
        return {
            "n": n,
            "actual_hz": 0.0,
            "mean_us": 0.0,
            "min_us": 0.0,
            "max_us": 0.0,
            "std_us": 0.0,
            "p2p_us": 0.0,
            "valid_expected": valid_expected,
            "zero_mask": zero_mask,
            "partial_mask": partial_mask,
            "per_sensor_hz": {},
        }

    ts_us = np.array([f.timestamp_s * 1e6 for f in frames_rx], dtype=np.float64)
    dts_us = np.diff(ts_us)
    span_s = max((ts_us[-1] - ts_us[0]) / 1e6, 1e-6)
    per_sensor_hz = {}
    for idx, name in enumerate(SENSOR_NAMES):
        cnt = int(np.sum((masks & (1 << idx)) != 0))
        per_sensor_hz[name] = cnt / span_s
    return {
        "n": n,
        "actual_hz": (n - 1) / span_s,
        "mean_us": float(np.mean(dts_us)),
        "min_us": float(np.min(dts_us)),
        "max_us": float(np.max(dts_us)),
        "std_us": float(np.std(dts_us)),
        "p2p_us": float(np.max(dts_us) - np.min(dts_us)),
        "valid_expected": valid_expected,
        "zero_mask": zero_mask,
        "partial_mask": partial_mask,
        "per_sensor_hz": per_sensor_hz,
    }


def _pump(ms: int) -> None:
    app = QCoreApplication.instance()
    end_t = time.perf_counter() + ms / 1000.0
    while time.perf_counter() < end_t:
        app.processEvents()
        time.sleep(0.005)


def run_link_check(
    port: str,
    rates: list[int],
    rate_sec: float,
    soak_sec: float,
    soak_rate: int,
    expected_mask: int,
    save_csv: bool,
    out_dir: str,
) -> int:
    app = QCoreApplication.instance() or QCoreApplication(sys.argv)
    usb = UsbSerialSource(port=port, auto_reconnect=True)
    recorder = SessionRecorder(output_dir=out_dir) if save_csv else None

    frames_rx = []
    errors_rx = []
    usb.frame_ready.connect(lambda f: (frames_rx.append(f), recorder.enqueue(f) if recorder else None))
    usb.error_occurred.connect(lambda e: errors_rx.append(e))

    print(f"[Stage A/B] Opening USB CDC port '{port or 'AUTO (STM32 VID 0483)'}' (expected_mask=0x{expected_mask:02x})...")
    usb.start_stream()

    # Wait up to 4 s for initial binary packet sync
    t_wait = time.perf_counter()
    while not frames_rx and (time.perf_counter() - t_wait) < 4.0:
        _pump(25)

    if not frames_rx:
        print("[FAIL] No telemetry packets received within 4.0 s.")
        for err in errors_rx:
            print(f"       Error: {err}")
        usb.stop_stream()
        return 2

    if recorder:
        csv_path = recorder.start_recording(
            session_meta={
                "source_mode": "USB",
                "sample_rate_hz": int(rates[0] if rates else soak_rate),
                "stage_a_diagnostic": True,
            }
        )
        print(f"[INFO] Logging raw unmodified hardware stream to: {csv_path}")

    overall_pass = True

    # 1. Rate sweep (50, 100, 200, 400, 500 Hz)
    for hz in rates:
        usb.set_sample_rate(hz)
        _pump(250)  # allow command settle & drain queued cross-thread signals
        frames_rx.clear()
        usb.reset_diagnostics()

        t0 = time.perf_counter()
        _pump(int(rate_sec * 1000))
        dt = time.perf_counter() - t0
        snap = usb.diagnostics_snapshot()
        n = len(frames_rx)
        tstats = _compute_mcu_timing_stats(frames_rx, expected_mask)
        masks = {f.active_mask for f in frames_rx}
        mask_ok = masks == {expected_mask & 0x1F}
        link_ok = (snap["total_link_errors"] == 0) and (snap["dropped_frames"] == 0) and mask_ok
        if not link_ok and hz <= 200:
            overall_pass = False

        hf = decode_hw_flags(frames_rx[-1].hw_flags) if frames_rx else {}
        mask_str = ", ".join(hex(m) for m in sorted(masks)) if masks else "NONE"
        missing = [SENSOR_NAMES[i] for i in range(5) if frames_rx and not (frames_rx[-1].active_mask & (1 << i))]
        miss_str = ",".join(missing) if missing else "none"
        print(
            f"[RATE {hz:>3d} Hz | {dt:.2f}s] rx={n:>5d} (MCU={tstats['actual_hz']:6.2f} Hz) | "
            f"dt_us(mean={tstats['mean_us']:.1f}, min={tstats['min_us']:.0f}, max={tstats['max_us']:.0f}, "
            f"std={tstats['std_us']:.1f}, p2p={tstats['p2p_us']:.0f}) | "
            f"mask={mask_str} (valid={tstats['valid_expected']}/{n}, 0x00={tstats['zero_mask']}, partial={tstats['partial_mask']}, missing={miss_str}) | "
            f"CRC={snap['crc_errors']} COBS={snap['cobs_errors']} Mal={snap['malformed_packets']} Drops={snap['dropped_frames']} | "
            f"Flags={hf.get('temp_source', '?')}, Cont={hf.get('continuous_mode')}, AutoSR={hf.get('auto_sr_enabled')} "
            f"-> {'PASS' if link_ok else 'WARN/FAIL'}"
        )

    # 2. Pause / Resume / Degauss ('Z') handshake verification
    print("[Stage A/B] Testing Pause -> Diagnostics ('I') -> Degauss ('Z') -> Resume...")
    usb.set_sample_rate(soak_rate)
    _pump(150)
    usb.pause_stream()
    _pump(250)
    usb.request_diagnostics()
    _pump(300)
    usb.trigger_degauss()
    _pump(300)
    frames_before_resume = len(frames_rx)
    usb.resume_stream()
    _pump(800)
    resumed_ok = len(frames_rx) > frames_before_resume
    snap_ctrl = usb.diagnostics_snapshot()
    print(
        f"[CTRL HANDSHAKE] resumed={resumed_ok} | ACKs={snap_ctrl['ascii_ack_count']} | "
        f"last_ack='{snap_ctrl['last_ascii_line']}' | CRC={snap_ctrl['crc_errors']} COBS={snap_ctrl['cobs_errors']}"
    )
    if not resumed_ok:
        overall_pass = False

    # 3. Sustained soak
    if soak_sec > 0:
        print(f"[Stage A/B] Running sustained {soak_sec:.1f}s soak @ {soak_rate} Hz...")
        _pump(100)  # drain in-flight queued frames from resume handshake
        usb.reset_diagnostics()
        frames_rx.clear()
        t0 = time.perf_counter()
        _pump(int(soak_sec * 1000))
        dt = time.perf_counter() - t0
        snap = usb.diagnostics_snapshot()
        tstats = _compute_mcu_timing_stats(frames_rx, expected_mask)
        monotonic = all(
            frames_rx[i].timestamp_s > frames_rx[i - 1].timestamp_s
            for i in range(1, len(frames_rx))
        ) if len(frames_rx) > 1 else False
        soak_ok = (snap["total_link_errors"] == 0) and (snap["dropped_frames"] == 0) and monotonic and (tstats["valid_expected"] == len(frames_rx))
        if not soak_ok:
            overall_pass = False
        print(
            f"[SOAK {dt:.1f}s] rx={len(frames_rx)} (MCU={tstats['actual_hz']:.2f} Hz) | monotonic_ts={monotonic} | "
            f"dt_us(std={tstats['std_us']:.1f}, p2p={tstats['p2p_us']:.0f}) | "
            f"valid={tstats['valid_expected']}/{len(frames_rx)} | "
            f"CRC={snap['crc_errors']} COBS={snap['cobs_errors']} Malformed={snap['malformed_packets']} "
            f"Drops={snap['dropped_frames']} Reconn={snap['reconnect_count']} -> {'PASS' if soak_ok else 'FAIL'}"
        )

    if recorder:
        recorder.stop_recording()
        print(f"[INFO] Saved raw CSV + SHA-256 metadata sidecar: {recorder.last_meta_path}")

    usb.stop_stream()
    return 0 if overall_pass else 1


def main() -> int:
    parser = argparse.ArgumentParser(description="Megnito Rev 2.0 Stage A/B USB CDC hardware validator.")
    parser.add_argument("--list-ports", action="store_true", help="List available serial ports and exit")
    parser.add_argument("--find-usb-port", action="store_true", help="Print detected Megnito USB CDC port (VID 0483:5740) and exit")
    parser.add_argument("--port", default="", help="Serial device (e.g. COM9). Empty = auto-detect STM32")
    parser.add_argument("--rates", type=int, nargs="*", default=[50, 100, 200, 400, 500], help="Rates to sweep (Hz)")
    parser.add_argument("--rate-sec", type=float, default=5.0, help="Duration per rate step (s)")
    parser.add_argument("--soak-sec", type=float, default=10.0, help="Sustained soak duration (s)")
    parser.add_argument("--soak-rate", type=int, default=100, help="Sampling rate for sustained soak (Hz)")
    parser.add_argument("--expected-mask", default="0x1F", help="Expected active sensor bitmask (e.g. 0x1F for 5 sensors, 0x1D for 4 online)")
    parser.add_argument("--save-csv", action="store_true", help="Record unmodified raw CSV + .meta.json")
    parser.add_argument("--out-dir", default="magsense_app/recordings", help="Recording output directory")
    args = parser.parse_args()

    if args.find_usb_port:
        for p in list_available_ports():
            hwid = p["hwid"].upper()
            if "0483:5740" in hwid or "VID_0483&PID_5740" in hwid:
                print(p["device"])
                return 0
        return 0

    if args.list_ports:
        ports = list_available_ports()
        if not ports:
            print("No serial ports detected.")
        for p in ports:
            print(f"{p['device']:10s} | {p['description']} | {p['hwid']}")
        return 0

    return run_link_check(
        port=args.port,
        rates=args.rates,
        rate_sec=args.rate_sec,
        soak_sec=args.soak_sec,
        soak_rate=args.soak_rate,
        expected_mask=int(args.expected_mask, 0),
        save_csv=args.save_csv,
        out_dir=args.out_dir,
    )


if __name__ == "__main__":
    sys.exit(main())
