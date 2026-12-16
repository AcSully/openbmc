"""Zephyr MCUmgr SMP-over-console UART framing."""

import base64
import struct
import time
from abc import ABC, abstractmethod


PKT = b"\x06\x09"
FRAG = b"\x04\x14"
FRAME_RAW_LIMIT = 90  # 120 Base64 characters, below Zephyr's default 127-byte MTU.


class TransportError(RuntimeError):
    pass


class SmpTransport(ABC):
    """Bus-independent interface carrying complete SMP request/response packets."""

    @abstractmethod
    def exchange(self, packet: bytes) -> bytes:
        """Send one complete SMP packet and return its complete response packet."""

    @abstractmethod
    def close(self) -> None:
        """Release transport resources."""


def crc16_itu_t(data: bytes) -> int:
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def encode_packet(packet: bytes) -> bytes:
    """Encode one SMP packet using Zephyr's Base64 serial console framing."""
    if len(packet) > 0xFFFF - 2:
        raise TransportError("SMP packet exceeds serial framing length field")
    framed = struct.pack(">H", len(packet) + 2) + packet + struct.pack(">H", crc16_itu_t(packet))
    frames = []
    for offset in range(0, len(framed), FRAME_RAW_LIMIT):
        marker = PKT if offset == 0 else FRAG
        frames.append(marker + base64.b64encode(framed[offset:offset + FRAME_RAW_LIMIT]) + b"\n")
    return b"".join(frames)


class SerialTransport(SmpTransport):
    """Synchronous request/response transport for a dedicated UART."""

    def __init__(self, port: str, baudrate: int = 115200, timeout: float = 5.0):
        try:
            import serial
        except ImportError as exc:
            raise TransportError("pyserial is required") from exc
        self._serial = serial.Serial(port=port, baudrate=baudrate, timeout=timeout,
                                     write_timeout=timeout, exclusive=True)
        self.timeout = timeout

    def close(self) -> None:
        self._serial.close()

    def exchange(self, packet: bytes) -> bytes:
        self._serial.reset_input_buffer()
        self._serial.write(encode_packet(packet))
        self._serial.flush()
        return self._read_packet()

    def _read_packet(self) -> bytes:
        deadline = time.monotonic() + self.timeout
        assembled = bytearray()
        expected = None
        while time.monotonic() < deadline:
            line = self._serial.read_until(b"\n")
            if not line:
                continue
            if line.startswith(PKT):
                assembled.clear()
                expected = None
                encoded = line[2:-1]
            elif line.startswith(FRAG) and assembled:
                encoded = line[2:-1]
            else:
                # Ignore console noise; the SMP UART must still be dedicated to updates.
                continue
            try:
                assembled.extend(base64.b64decode(encoded, validate=True))
            except ValueError:
                assembled.clear()
                expected = None
                continue
            if expected is None and len(assembled) >= 2:
                expected = 2 + struct.unpack(">H", assembled[:2])[0]
            if expected is not None and len(assembled) >= expected:
                if len(assembled) != expected:
                    raise TransportError("SMP serial frame contains excess bytes")
                packet = bytes(assembled[2:-2])
                received_crc = struct.unpack(">H", assembled[-2:])[0]
                if crc16_itu_t(packet) != received_crc:
                    raise TransportError("SMP serial CRC mismatch")
                return packet
        raise TransportError("Timed out waiting for SMP UART response")
