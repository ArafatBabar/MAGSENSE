"""USB CDC / Serial hardware transport implementing SensorDataSource (Rev 1 & Rev 2)."""

import struct
import threading
import time
import numpy as np
import serial
import serial.tools.list_ports
from PySide6.QtCore import QThread, Signal

from acquisition.frame import MagFrame
from comm.base_source import SensorDataSource


class CobsDecodeError(ValueError):
    """Raised when a COBS-encoded frame is malformed."""


def cobs_decode(data: bytes) -> bytes:
    """Decode Consistent Overhead Byte Stuffing (COBS) without external dependencies."""
    out = bytearray()
    idx = 0
    n = len(data)
    while idx < n:
        code = data[idx]
        if code == 0:
            raise CobsDecodeError("Unexpected zero byte in COBS frame")
        idx += 1
        end = idx + code - 1
        if end > n:
            raise CobsDecodeError("COBS frame truncated")
        out.extend(data[idx:end])
        idx = end
        if code < 0xFF and idx < n:
            out.append(0)
    return bytes(out)


PACKET_V1_FORMAT = "<If5f5f5fB"
PACKET_V1_SIZE = struct.calcsize(PACKET_V1_FORMAT)

PACKET_V2_FORMAT = "<BBHIff5f5f5fBBHH"
PACKET_V2_SIZE = struct.calcsize(PACKET_V2_FORMAT)
PACKET_V2_MAGIC = 0xA5
PACKET_V2_VERSION = 0x02

_TEMP_SOURCE_NAMES = {
    0: "None",
    1: "TMP112",
    2: "MMC5983MA",
    3: "MCU Die",
}


def decode_hw_flags(hw_flags: int) -> dict:
    """Decode SensorPacketV2.hwFlags bitfield matching firmware_v2/include/protocol/Packet.h."""
    f = int(hw_flags) & 0xFF
    temp_code = (f >> 5) & 0x07
    return {
        "tmp112_present": bool(f & 0x01),
        "button_pressed": bool(f & 0x02),
        "can_active": bool(f & 0x04),
        "continuous_mode": bool(f & 0x08),
        "auto_sr_enabled": bool(f & 0x10),
        "temp_source_code": temp_code,
        "temp_source": _TEMP_SOURCE_NAMES.get(temp_code, f"Unknown({temp_code})"),
    }


def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if (crc & 0x8000) else (crc << 1) & 0xFFFF
    return crc


def list_available_ports() -> list[dict]:
    result = []
    for p in serial.tools.list_ports.comports():
        hwid = p.hwid or ""
        desc = p.description or p.device
        is_stm = ("0483:5740" in hwid.upper()) or ("VID_0483" in hwid.upper()) or ("stm32" in desc.lower())
        result.append({
            "device": p.device,
            "description": f"Megnito Rev 2 ({desc})" if is_stm else desc,
            "hwid": hwid,
            "is_stm": is_stm,
        })
    result.sort(key=lambda item: (0 if item["is_stm"] else 1, item["device"]))
    return result


class _SerialReaderThread(QThread):
    def __init__(self, source: "UsbSerialSource"):
        super().__init__(source)
        self._src = source

    def run(self) -> None:
        self._src._reader_loop()


class UsbSerialSource(SensorDataSource):
    """COBS + CRC-16 USB CDC driver for Megnito Rev 2.0 (STM32G431) and Rev 1.0 (ESP32)."""

    link_stats_changed = Signal(int, int)   # (total_link_errors, dropped_frames)
    diagnostics_changed = Signal(dict)      # Detailed counters + decoded hw_flags + ASCII ACKs

    def __init__(
        self,
        port: str = "",
        baudrate: int = 921600,
        auto_reconnect: bool = True,
        serial_factory=None,
        parent=None,
    ):
        super().__init__(parent)
        self._port = port
        self._baudrate = baudrate
        self._auto_reconnect = bool(auto_reconnect)
        self._serial_factory = serial_factory or serial.Serial
        self._sample_rate_hz = 100
        self._running = False
        self._paused = False
        self._serial = None
        self._thread: _SerialReaderThread | None = None
        self._tx_lock = threading.Lock()

        # 64-bit unwrapped MCU microsecond accumulator (survives >71.58 min uint32 wraparound)
        self._prev_raw_ts_us: int | None = None
        self._accum_ts_us: int = 0
        self._last_seq: int | None = None

        # Granular link diagnostic counters
        self.crc_errors = 0
        self.cobs_errors = 0
        self.malformed_packets = 0
        self.dropped_frames = 0
        self.ascii_ack_count = 0
        self.reconnect_count = 0
        self.rx_frames = 0
        self.rx_bytes = 0
        self.last_ascii_line = ""
        self.last_hw_flags = decode_hw_flags(0)
        self.last_active_mask = 0

    def reset_diagnostics(self, reset_timebase: bool = False) -> None:
        if reset_timebase:
            self._prev_raw_ts_us = None
            self._accum_ts_us = 0
        self._last_seq = None
        self.crc_errors = 0
        self.cobs_errors = 0
        self.malformed_packets = 0
        self.dropped_frames = 0
        self.ascii_ack_count = 0
        self.reconnect_count = 0
        self.rx_frames = 0
        self.rx_bytes = 0
        self.last_ascii_line = ""
        self.last_hw_flags = decode_hw_flags(0)
        self.last_active_mask = 0

    def diagnostics_snapshot(self) -> dict:
        return {
            "port": self._port,
            "crc_errors": self.crc_errors,
            "cobs_errors": self.cobs_errors,
            "malformed_packets": self.malformed_packets,
            "total_link_errors": self.crc_errors + self.cobs_errors + self.malformed_packets,
            "dropped_frames": self.dropped_frames,
            "ascii_ack_count": self.ascii_ack_count,
            "reconnect_count": self.reconnect_count,
            "rx_frames": self.rx_frames,
            "rx_bytes": self.rx_bytes,
            "last_ascii_line": self.last_ascii_line,
            "active_mask": self.last_active_mask,
            "hw_flags": dict(self.last_hw_flags),
        }

    def _emit_link_diagnostics(self) -> None:
        total_err = self.crc_errors + self.cobs_errors + self.malformed_packets
        self.link_stats_changed.emit(total_err, self.dropped_frames)
        self.diagnostics_changed.emit(self.diagnostics_snapshot())

    def set_port(self, port: str) -> None:
        self._port = port

    def start_stream(self) -> None:
        if self._running:
            return
        if not self._port:
            ports = list_available_ports()
            stm = [p["device"] for p in ports if "0483" in p["hwid"].lower() or "stm32" in p["description"].lower()]
            self._port = stm[0] if stm else (ports[-1]["device"] if ports else "COM9")

        self._running = True
        self._paused = False
        self.reset_diagnostics(reset_timebase=True)
        self._thread = _SerialReaderThread(self)
        self._thread.start()

    def pause_stream(self) -> None:
        """Send firmware pause command ('P') without dropping USB CDC serial handle."""
        if not self._running:
            return
        self._paused = True
        self.send_command(b"P")
        self.status_changed.emit(False, f"USB PAUSED ({self._port})")

    def resume_stream(self) -> None:
        """Resume firmware streaming ('S') cleanly on open serial handle."""
        if not self._running:
            self.start_stream()
            return
        self._paused = False
        self._last_seq = None  # Avoid false gap across intentional pause window
        self.send_command(b"S")
        self.status_changed.emit(True, f"USB CONNECTED ({self._port})")

    def stop_stream(self) -> None:
        self._running = False
        self._paused = False
        self.send_command(b"P")
        if self._thread and self._thread.isRunning():
            self._thread.wait(1500)
        self._thread = None

    def set_sample_rate(self, hz: int) -> None:
        self._sample_rate_hz = int(hz)
        rate_map = {50: b"1", 100: b"2", 200: b"3", 400: b"4", 500: b"5"}
        closest = min(rate_map.keys(), key=lambda k: abs(k - self._sample_rate_hz))
        self.send_command(rate_map[closest])

    def trigger_degauss(self) -> None:
        self.send_command(b"Z")

    def request_diagnostics(self) -> None:
        """Query firmware human-readable diagnostic dump ('I' when paused)."""
        self.send_command(b"I")

    def _unwrap_timestamp_s(self, ts_us: int) -> float:
        ts_u32 = int(ts_us) & 0xFFFFFFFF
        if self._prev_raw_ts_us is None:
            self._prev_raw_ts_us = ts_u32
            self._accum_ts_us = 0
        else:
            delta_us = (ts_u32 - self._prev_raw_ts_us) & 0xFFFFFFFF
            self._prev_raw_ts_us = ts_u32
            self._accum_ts_us += delta_us
        return self._accum_ts_us / 1e6

    def send_command(self, cmd: bytes) -> None:
        with self._tx_lock:
            if self._serial and self._serial.is_open:
                try:
                    self._serial.write(cmd)
                    self._serial.flush()
                except Exception as exc:
                    self.error_occurred.emit(f"USB write failed: {exc}")

    def _parse_frame(self, decoded: bytes) -> MagFrame | None:
        if len(decoded) == PACKET_V2_SIZE:
            if decoded[0] != PACKET_V2_MAGIC or decoded[1] != PACKET_V2_VERSION:
                self.malformed_packets += 1
                self._emit_link_diagnostics()
                return None
            if crc16_ccitt(decoded[:-2]) != struct.unpack("<H", decoded[-2:])[0]:
                self.crc_errors += 1
                self._emit_link_diagnostics()
                return None
            u = struct.unpack(PACKET_V2_FORMAT, decoded)
            seq = int(u[2])
            if self._last_seq is not None and not self._paused:
                expected = (self._last_seq + 1) & 0xFFFF
                if seq != expected:
                    delta = (seq - expected) & 0xFFFF
                    if delta < 5000:
                        self.dropped_frames += delta
                        self._emit_link_diagnostics()
            self._last_seq = seq

            t_s = self._unwrap_timestamp_s(u[3])
            mag = np.column_stack([u[6:11], u[11:16], u[16:21]]).astype(np.float32)
            active_mask = int(u[21])
            hw_flags = int(u[22])
            self.last_active_mask = active_mask
            self.last_hw_flags = decode_hw_flags(hw_flags)
            return MagFrame(
                timestamp_s=t_s,
                seq=seq,
                mag_xyz_ut=mag,
                board_temp_c=float(u[4]),
                mcu_temp_c=float(u[5]),
                active_mask=active_mask,
                sample_rate_hz=int(u[23]),
                source_mode="USB-V2",
                hw_flags=hw_flags,
            )

        if len(decoded) == PACKET_V1_SIZE:
            u = struct.unpack(PACKET_V1_FORMAT, decoded)
            t_s = self._unwrap_timestamp_s(u[0])
            mag = np.column_stack([u[2:7], u[7:12], u[12:17]]).astype(np.float32)
            self.last_active_mask = int(u[17])
            return MagFrame(
                timestamp_s=t_s,
                seq=0,
                mag_xyz_ut=mag,
                board_temp_c=float(u[1]),
                mcu_temp_c=0.0,
                active_mask=int(u[17]),
                sample_rate_hz=100,
                source_mode="USB-V1",
            )

        self.malformed_packets += 1
        self._emit_link_diagnostics()
        return None

    def _record_ascii_lines(self, raw_prefix: bytes) -> None:
        text = raw_prefix.decode("ascii", errors="ignore").strip()
        if not text:
            return
        lines = [ln.strip() for ln in text.splitlines() if ln.strip()]
        if lines:
            self.ascii_ack_count += len(lines)
            self.last_ascii_line = lines[-1]
            self.diagnostics_changed.emit(self.diagnostics_snapshot())

    def process_raw_buffer(self, buf: bytearray) -> list[MagFrame]:
        """Extract 0x00-delimited COBS frames from stream buffer while handling ASCII ACKs cleanly."""
        frames: list[MagFrame] = []
        if len(buf) > 8192:
            del buf[:-512]

        while b"\x00" in buf:
            end = buf.index(b"\x00")
            enc = bytes(buf[:end])
            del buf[: end + 1]
            if not enc:
                continue

            # If firmware printed an ASCII status line ending in '\n' before appending COBS bytes
            nl_idx = enc.rfind(b"\n")
            if nl_idx >= 0 and len(enc) > PACKET_V2_SIZE + 4:
                prefix = enc[: nl_idx + 1]
                tail = enc[nl_idx + 1 :]
                if b"[ACK]" in prefix or b"MEGNITO" in prefix or all(32 <= b < 127 or b in (9, 10, 13) for b in prefix):
                    self._record_ascii_lines(prefix)
                    enc = tail
                    if not enc:
                        continue

            try:
                decoded = cobs_decode(enc)
            except CobsDecodeError:
                # Printable pre-sync banners or firmware [ACK] status lines should not count as COBS errors
                is_ascii_ctrl = b"[ACK]" in enc or b"MEGNITO" in enc or b"=====" in enc
                if is_ascii_ctrl or (self.rx_frames == 0 and all(32 <= b < 127 or b in (9, 10, 13) for b in enc)):
                    self._record_ascii_lines(enc)
                else:
                    self.cobs_errors += 1
                    self._emit_link_diagnostics()
                continue

            frame = self._parse_frame(decoded)
            if frame is not None:
                self.rx_frames += 1
                frames.append(frame)

        # Strip pure completed ASCII lines even if no 0x00 delimiter has arrived yet (e.g., while paused)
        if b"\x00" not in buf and b"\n" in buf:
            last_nl = buf.rfind(b"\n")
            prefix = bytes(buf[: last_nl + 1])
            if all(32 <= b < 127 or b in (9, 10, 13) for b in prefix):
                self._record_ascii_lines(prefix)
                del buf[: last_nl + 1]

        return frames

    def _open_serial(self):
        ser = self._serial_factory(self._port, self._baudrate, timeout=0.1)
        try:
            ser.dtr = True
            ser.reset_input_buffer()
        except Exception:
            pass
        return ser

    def _reader_loop(self) -> None:
        buf = bytearray()
        ever_connected = False
        attempt = 0

        while self._running:
            try:
                self._serial = self._open_serial()
                if ever_connected:
                    self.reconnect_count += 1
                ever_connected = True
                attempt = 0
                buf.clear()
                self._last_seq = None

                time.sleep(0.05)
                self.set_sample_rate(self._sample_rate_hz)
                if not self._paused:
                    self.send_command(b"S")
                self.status_changed.emit(True, f"USB CONNECTED ({self._port})")
                self.diagnostics_changed.emit(self.diagnostics_snapshot())

                rx_since_open = 0
                last_s = time.time()

                while self._running:
                    if not self._paused and rx_since_open == 0 and (time.time() - last_s) > 1.2:
                        self.send_command(b"S")
                        last_s = time.time()

                    n = self._serial.in_waiting
                    if n > 0:
                        chunk = self._serial.read(n)
                        if chunk:
                            self.rx_bytes += len(chunk)
                            buf.extend(chunk)
                            for frame in self.process_raw_buffer(buf):
                                rx_since_open += 1
                                self.frame_ready.emit(frame)
                    else:
                        QThread.msleep(1)

            except Exception as exc:
                msg = str(exc)
                if "31" in msg and "not functioning" in msg.lower():
                    msg = f"{exc} — USB CDC control stalled (MCU halted/resetting on SWD or faulty USB-C data link)"
                self.error_occurred.emit(f"USB Serial Error ({self._port}): {msg}")
                with self._tx_lock:
                    if self._serial is not None:
                        try:
                            if self._serial.is_open:
                                self._serial.close()
                        except Exception:
                            pass
                        self._serial = None

                if not self._running or not self._auto_reconnect or attempt >= 5:
                    self.status_changed.emit(False, f"USB ERROR ({self._port})")
                    break

                attempt += 1
                self.status_changed.emit(False, f"USB RECONNECTING ({attempt}/5)...")
                backoff_s = min(2.0, 0.4 * attempt)
                t_wait0 = time.time()
                while self._running and (time.time() - t_wait0) < backoff_s:
                    QThread.msleep(50)

        with self._tx_lock:
            if self._serial is not None:
                try:
                    if self._serial.is_open:
                        self._serial.close()
                except Exception:
                    pass
                self._serial = None
        self.status_changed.emit(False, "USB DISCONNECTED")
