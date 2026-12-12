"""Phase C USB CDC LED diagnostic verifier for Megnito Rev 2.0.

Exercises live operational LED transitions over the existing serial interface
('P', 'I', 'Z', 'S', DTR disconnect/reconnect) and, when built into firmware,
cycles through all 13 states via the dedicated 'L' / 'l' diagnostic commands.
"""

import argparse
import sys
import time
import serial
import serial.tools.list_ports


def _find_megnito_port(preferred: str = "") -> str:
    if preferred:
        return preferred
    for p in serial.tools.list_ports.comports():
        if p.vid == 0x0483 and p.pid == 0x5740:
            return p.device
    raise RuntimeError("No Megnito USB CDC port (VID_0483&PID_5740) found")


def _drain_ascii(ser: serial.Serial, wait_s: float = 0.45) -> str:
    deadline = time.time() + wait_s
    buf = bytearray()
    while time.time() < deadline:
        n = ser.in_waiting
        if n:
            buf.extend(ser.read(n))
        else:
            time.sleep(0.02)
    return buf.decode("ascii", errors="replace").strip()


def run_live_sequence(port: str, dwell_s: float, walk_diag_cmd: bool) -> int:
    port_name = _find_megnito_port(port)
    print(f"[Phase C] Connecting to {port_name}...")

    with serial.Serial(port_name, 115200, timeout=0.2, write_timeout=1.0) as ser:
        ser.dtr = True
        time.sleep(0.25)
        ser.reset_input_buffer()

        print("\n--- 1. Pause + Diagnostics ('P', 'I') ---")
        ser.write(b"PI")
        ser.flush()
        print(_drain_ascii(ser, 0.7))

        print(f"\n--- 2. Degauss Pulse ('Z', {dwell_s:.1f}s observe) ---")
        ser.write(b"Z")
        ser.flush()
        print(_drain_ascii(ser, 0.4))
        time.sleep(max(0.0, dwell_s - 0.4))

        print(f"\n--- 3. Resume Streaming ('S', {dwell_s:.1f}s observe) ---")
        ser.write(b"S")
        ser.flush()
        time.sleep(dwell_s)
        n_rx = ser.in_waiting
        ser.write(b"P")
        ser.flush()
        _drain_ascii(ser, 0.25)
        print(f"[OBS] Received {n_rx} binary stream bytes before pause ('P').")

        if walk_diag_cmd:
            print(f"\n--- 4. Dedicated LED Diagnostic Cycle ('L' x 14, dwell {dwell_s:.1f}s/step) ---")
            for step in range(14):
                ser.write(b"L")
                ser.flush()
                reply = _drain_ascii(ser, 0.4)
                print(reply or f"[INFO] Step {step + 1}: no 'L' reply (flashed build predates 'L' command)")
                if step == 0 and not reply:
                    break
                time.sleep(max(0.0, dwell_s - 0.4))
            ser.write(b"l")
            ser.flush()
            _drain_ascii(ser, 0.2)

        print("\n--- 5. USB DTR Disconnect -> Reconnect Transition ---")
        ser.dtr = False
        time.sleep(min(1.5, dwell_s))
        ser.dtr = True
        time.sleep(0.35)
        ser.reset_input_buffer()
        ser.write(b"PI")
        ser.flush()
        print(_drain_ascii(ser, 0.7))

    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Megnito Rev 2.0 Phase C LED diagnostic driver.")
    parser.add_argument("--port", default="", help="Serial port (default: auto-detect VID 0483:5740)")
    parser.add_argument("--dwell", type=float, default=1.0, help="Observation dwell per state (s)")
    parser.add_argument("--walk-diag", action="store_true", help="Send 'L' command to cycle all 13 LED states")
    args = parser.parse_args()
    return run_live_sequence(args.port, args.dwell, args.walk_diag)


if __name__ == "__main__":
    sys.exit(main())
